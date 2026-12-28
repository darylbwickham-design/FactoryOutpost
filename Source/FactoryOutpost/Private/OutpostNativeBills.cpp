#include "OutpostWorldState.h"
#include "OutpostPolicy.h"
#include "OutpostCampaignSite.h"
#include "FGGamePhase.h"
#include "FGGamePhaseManager.h"
#include "FGGameState.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "EngineUtils.h"
#include "Algo/AllOf.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "FGRecipe.h"
#include "UObject/UnrealType.h"

static int32 BillAmount(const TArray<FItemAmount>& Bill,TSubclassOf<UFGItemDescriptor> Item)
{
    const auto* Row=Bill.FindByPredicate([Item](const FItemAmount& Entry){return Entry.ItemClass==Item;});
    return Row?Row->Amount:0;
}

bool AOutpostWorldState::ValidateNativeBills(const UOutpostProfile& Profile,TArray<FString>& Errors) const
{
    if (Profile.NativeBills.IsEmpty() && ProgressionSelection.NativeBills.IsEmpty()) return true;
    auto* State=GetWorld()->GetGameState<AFGGameState>();
    auto* Manager=State?State->GetGamePhaseManager():nullptr;
    if (!Manager)
    {
        Errors.Add(TEXT("Wait for Project Assembly to finish loading."));
        return false;
    }
    for (const auto& Bill:Profile.NativeBills)
    {
        auto* Phase=Bill.Phase.LoadSynchronous();
        const auto* Original=OriginalPhaseBills.FindByPredicate([Phase](const FOutpostPhaseBill& Entry){return Entry.Phase.Get()==Phase;});
        if (!Phase || Manager->GetGamePhaseIndexFromGamePhase(Phase)<0 ||
            !Phase->GetPathName().StartsWith(TEXT("/Game/FactoryGame/GamePhases/GP_Project_Assembly_Phase_")) ||
            (Original?Original->Cost.IsEmpty():Phase->mCosts.IsEmpty()))
            Errors.Add(FString::Printf(TEXT("%s is not an installed Project Assembly shipping bill."),*Bill.Phase.ToString()));
    }
    // A loaded world has saved its effective bill while the native asset has
    // reverted to stock. Rebinding exactly that paid definition is a restore.
    const auto Restoring=[&](const FOutpostPhaseBill& Bill)
    {
        return PreparingProvider && ProgressionSelection.NativeBills.ContainsByPredicate([&](const auto& Saved)
        {
            return Saved.Phase==Bill.Phase && Saved.Cost.Num()==Bill.Cost.Num() &&
                Algo::AllOf(Saved.Cost,[&](const FItemAmount& Item){return BillAmount(Bill.Cost,Item.ItemClass)==Item.Amount;});
        });
    };
    if (auto* Current=Manager->GetCurrentGamePhase())
    {
        const int32 CompletedIndex=Manager->GetGamePhaseIndexFromGamePhase(Current);
        const auto PreservesCompleted=[&](const FOutpostPhaseBill& Bill)
        {
            auto* Phase=Bill.Phase.Get();
            return !Phase || Restoring(Bill) || Manager->GetGamePhaseIndexFromGamePhase(Phase)>CompletedIndex ||
                (Bill.Cost.Num()==Phase->mCosts.Num() && Algo::AllOf(Bill.Cost,[&](const FItemAmount& Item)
                    {return BillAmount(Phase->mCosts,Item.ItemClass)==Item.Amount;}));
        };
        for(const auto& Bill:Profile.NativeBills)
            if(!PreservesCompleted(Bill))Errors.Add(TEXT("A completed native phase must keep its paid shipping bill."));
        for(const auto& Prior:OriginalPhaseBills)
            if(!Profile.NativeBills.ContainsByPredicate([&](const auto& Row){return Row.Phase==Prior.Phase;}) && !PreservesCompleted(Prior))
                Errors.Add(TEXT("Restoring stock would change a completed native shipping bill."));
    }
    auto* Target=Manager->GetTargetGamePhase();
    if (!Target || !Errors.IsEmpty()) return Errors.IsEmpty();
    const auto IsTarget=[Target](const FOutpostPhaseBill& Bill){return Bill.Phase.Get()==Target;};
    const auto* Incoming=Profile.NativeBills.FindByPredicate(IsTarget);
    const auto* Baseline=OriginalPhaseBills.FindByPredicate(IsTarget);
    if (!Incoming && !Baseline) return true;
    const auto& NewCost=Incoming?Incoming->Cost:Baseline->Cost;
    for (TActorIterator<AFGBuildableSpaceElevator> It(GetWorld());It;++It)
        if ((!Incoming || !Restoring(*Incoming)) && !It->GetIsDismantled() &&
            (It->GetSpaceElevatorState()!=ESpaceElevatorState::ESES_Load || !It->GetInteractingPlayers().IsEmpty()))
        {
            Errors.Add(TEXT("Close the elevator terminal and finish any current send before editing its bill."));
            return false;
        }

    // Keep the native saved ledger and verify the new bill can account for every paid item.
    const auto* Ledger=FindFProperty<FArrayProperty>(AFGGamePhaseManager::StaticClass(),TEXT("mTargetGamePhasePaidOffCosts"));
    if (!Ledger || !Ledger->Inner->IsA<FStructProperty>() ||
        CastFieldChecked<FStructProperty>(Ledger->Inner)->Struct!=FItemAmount::StaticStruct())
    {
        Errors.Add(TEXT("The active native payment ledger is unavailable."));
        return false;
    }
    const auto& Payments=*Ledger->ContainerPtrToValuePtr<TArray<FItemAmount>>(Manager);
    for (const auto& Paid:Payments)
        if (Paid.Amount>BillAmount(NewCost,Paid.ItemClass))
            Errors.Add(FString::Printf(TEXT("The new bill must retain at least %d of %s already paid."),
                Paid.Amount,*GetNameSafe(Paid.ItemClass.Get())));
    return Errors.IsEmpty();
}

static bool SameBill(const TArray<FItemAmount>& A,const TArray<FItemAmount>& B)
{
    return A.Num()==B.Num() && Algo::AllOf(A,[&](const auto& Item){return BillAmount(B,Item.ItemClass)==Item.Amount;});
}

void AOutpostWorldState::RestoreNativeBills()
{
    for (const auto& Original:OriginalPhaseBills)
        if (auto* Phase=Original.Phase.Get())
            if (const auto* Last=WrittenPhaseBills.FindByPredicate([&](const auto& Row){return Row.Phase==Original.Phase;});
                Last && SameBill(Phase->mCosts,Last->Cost)) Phase->mCosts=Original.Cost;
    WrittenPhaseBills.Reset();
    OriginalPhaseBills.Reset();
}

void AOutpostWorldState::UpdateNativeBills()
{
    RestoreNativeBills();
    if (SaveSchema!=1 || UOutpostCampaignSite::HasRecipeProvider(this)) return;
    for (const auto& Override:ProgressionSelection.NativeBills)
        if (auto* Phase=Override.Phase.LoadSynchronous())
        {
            auto& Original=OriginalPhaseBills.AddDefaulted_GetRef();
            Original.Phase=Phase;
            Original.Cost=Phase->mCosts;
            Phase->mCosts=Override.Cost;
            WrittenPhaseBills.Add(Override);
        }
}

static FArrayProperty* ConstructionIngredients()
{
    return FindFProperty<FArrayProperty>(UFGRecipe::StaticClass(),TEXT("mIngredients"));
}

static UFGRecipe* ConstructionRecipe(bool Hub,bool Replacement)
{
    static const TCHAR* Native[]={
        TEXT("/Game/FactoryGame/Recipes/Buildings/TowTruck/Recipe_SpaceElevator.Recipe_SpaceElevator_C"),
        TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_TradingPost.Recipe_TradingPost_C")};
    static const TCHAR* Outpost[]={
        TEXT("/FactoryOutpost/Buildings/Recipe_Rift.Recipe_Rift_C"),
        TEXT("/FactoryOutpost/Buildings/Recipe_Outpost.Recipe_Outpost_C")};
    auto* Class=LoadClass<UFGRecipe>(nullptr,Replacement?Outpost[Hub]:Native[Hub]);
    return Class?Class->GetDefaultObject<UFGRecipe>():nullptr;
}

bool OutpostPolicy::SeedConstructionBill(bool Hub,FOutpostConstructionBill& Bill)
{
    const auto* Recipe=ConstructionRecipe(Hub,false);
    if (!Recipe || Recipe->GetIngredients().IsEmpty()) return false;
    Bill.Hub=Hub;
    Bill.Cost=Recipe->GetIngredients();
    return true;
}

bool AOutpostWorldState::ValidateConstructionBills(const UOutpostProfile& Profile,TArray<FString>& Errors) const
{
    // Native dismantling derives the refund from the recipe. Keep that bill fixed
    // for as long as any building using it can still be dismantled.
    for (bool Hub:{false,true})
    {
        const auto Match=[Hub](const FOutpostConstructionBill& Row){return Row.Hub==Hub;};
        const auto* Old=BuildingSelection.ConstructionBills.FindByPredicate(Match);
        const auto* Proposed=Profile.ConstructionBills.FindByPredicate(Match);
        if (!Old&&!Proposed) continue;
        if (Old&&Proposed&&Old->Cost.Num()==Proposed->Cost.Num()&&Algo::AllOf(Old->Cost,[&](const FItemAmount& Item){
                return BillAmount(Proposed->Cost,Item.ItemClass)==Item.Amount;
            })) continue;
        if (!ConstructionIngredients() || !ConstructionRecipe(Hub,false) || !ConstructionRecipe(Hub,true))
        {
            Errors.Add(TEXT("The native and replacement build recipes must be available to change construction costs."));
            return false;
        }
        UClass* Type=Hub?AFGBuildableTradingPost::StaticClass():AFGBuildableSpaceElevator::StaticClass();
        for (TActorIterator<AFGBuildable> It(GetWorld(),Type);It;++It)
            if (!It->GetIsDismantled())
            {
                Errors.Add(Hub?TEXT("Remove the existing HUB before changing its construction bill."):
                    TEXT("Remove the existing Rift or Space Elevator before changing its construction bill."));
                break;
            }
    }
    return Errors.IsEmpty();
}

void AOutpostWorldState::RestoreConstructionBills()
{
    if (const auto* Field=ConstructionIngredients())
        for (const auto& Snapshot:OriginalConstructionBills)
            if (auto* Recipe=Snapshot.Recipe.Get(); Recipe && SameBill(Recipe->GetIngredients(),Snapshot.Written))
                *Field->ContainerPtrToValuePtr<TArray<FItemAmount>>(Recipe)=Snapshot.Cost;
    OriginalConstructionBills.Reset();
}

void AOutpostWorldState::UpdateConstructionBills()
{
    RestoreConstructionBills();
    if (SaveSchema!=1 || UOutpostCampaignSite::HasRecipeProvider(this)) return;
    const auto* Field=ConstructionIngredients();
    if (!Field) return;
    for (const auto& Bill:BuildingSelection.ConstructionBills)
        for (bool Replacement:{false,true})
            if (auto* Recipe=ConstructionRecipe(Bill.Hub,Replacement))
            {
                OriginalConstructionBills.Add({Recipe,Recipe->GetIngredients(),Bill.Cost});
                *Field->ContainerPtrToValuePtr<TArray<FItemAmount>>(Recipe)=Bill.Cost;
            }
}
