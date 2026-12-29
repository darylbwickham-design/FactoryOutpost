#include "OutpostWorldState.h"
#include "OutpostCampaignSite.h"
#include "OutpostProvider.h"
#include "OutpostPolicy.h"
#include "OutpostOrderRules.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostCampaignFoundation.h"
#include "OutpostShell.h"
#include "FGRecipe.h"
#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "Resources/FGResourceDescriptor.h"
#include "OutpostCarrierComponent.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "FGCharacterPlayer.h"
#include "FGGamePhase.h"
#include "FGGamePhaseManager.h"
#include "FGGameState.h"
#include "EngineUtils.h"
#include "FGInventoryComponent.h"
#include "FGDismantleInterface.h"
#include "FGRecipeManager.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "UObject/UnrealType.h"

// An item with no known producer may come from mining, scavenging or another
// provider. Reject a deadlock only when all known production routes are blocked.
static void ValidateProductionDependencies(UWorld* World,const UOutpostProfile& Profile,
    const TArray<FName>& Completed,TArray<FString>& Errors)
{
    const auto* Recipes=AFGRecipeManager::Get(World);
    if (!Recipes || (Profile.Orders.IsEmpty() && Profile.NativeBills.IsEmpty())) return;

    TMultiMap<UClass*,FName> ShipmentRecipes;
    TSet<UClass*> OrderRewards;
    TMap<UClass*,int32> RecipeTiers;
    const auto ForEachUnlockRecipe=[](UClass* Schematic,auto&& Visit)
    {
        for (auto* Unlock:UFGSchematic::GetUnlocks(Schematic))
            if (auto* Grants=Cast<UFGUnlockRecipe>(Unlock))
                for (const auto Recipe:Grants->GetRecipesToUnlock())
                    if (Recipe) Visit(Recipe.Get());
    };
    for (const auto& Order:Profile.Orders)
        for (const auto& Reward:Order.Unlocks)
            if (auto* Schematic=Reward.Get())
            {
                OrderRewards.Add(Schematic);
                ForEachUnlockRecipe(Schematic,[&](UClass* Recipe){ ShipmentRecipes.AddUnique(Recipe,Order.Id); });
            }
    for (const auto& Order:Profile.Orders)
        for (const auto& Reward:Order.RecipeUnlocks)
            if (auto* R=Reward.LoadSynchronous()) ShipmentRecipes.AddUnique(R,Order.Id);
    if (const auto* Manager=AFGSchematicManager::Get(World))
    {
        TArray<TSubclassOf<UFGSchematic>> Schematics;
        Manager->GetAllSchematics(Schematics);
        for (const auto Schematic:Schematics)
        {
            if (!Schematic || OrderRewards.Contains(Schematic.Get())) continue;
            const auto* Assignment=Profile.Tiers.FindByPredicate([&](const FOutpostTierAssignment& Entry)
                {return Entry.Schematic.Get()==Schematic.Get();});
            const int32 Tier=Assignment?Assignment->Tier:
                UFGSchematic::GetType(Schematic)==ESchematicType::EST_Milestone?UFGSchematic::GetTechTier(Schematic):0;
            ForEachUnlockRecipe(Schematic.Get(),[&](UClass* Recipe)
            {
                const int32* Other=RecipeTiers.Find(Recipe);
                RecipeTiers.Add(Recipe,Other?FMath::Min(*Other,Tier):Tier);
            });
        }
    }
    for (const auto Recipe:Recipes->GetAllAvailableRecipes())
        if (Recipe) RecipeTiers.Add(Recipe.Get(),0);

    struct FRoute
    {
        TArray<FItemAmount> Ingredients;
        TArray<FItemAmount> Products;
        TArray<FName> RequiredShipments;
        int32 NormalTier=0;
    };
    TArray<FRoute> Routes;
    TSet<UClass*> Manufactured;
    for (const auto Recipe:Recipes->GetAllRecipes())
    {
        if (!Recipe) continue;
        auto& Route=Routes.AddDefaulted_GetRef();
        Route.Ingredients=UFGRecipe::GetIngredients(World,Recipe);
        Route.Products=UFGRecipe::GetProducts(Recipe);
        ShipmentRecipes.MultiFind(Recipe.Get(),Route.RequiredShipments);
        if (const auto* Tier=RecipeTiers.Find(Recipe.Get())) Route.NormalTier=*Tier;
        else if (!Route.RequiredShipments.IsEmpty()) Route.NormalTier=INDEX_NONE;
        for (const auto& Product:Route.Products)
            if (Product.ItemClass) Manufactured.Add(Product.ItemClass.Get());
    }

    const auto* PhaseManager=AFGGamePhaseManager::Get(World);
    const auto UnknownOrRaw=[&](UClass* Item)
    {
        return Item && (!Manufactured.Contains(Item) || Item->IsChildOf(UFGResourceDescriptor::StaticClass()));
    };
    const auto Resolve=[&](int32 MaxTier,int32 LastPhase)
    {
        TSet<FName> ReachableOrders;
        for (FName Id:Completed) ReachableOrders.Add(Id);
        TSet<UClass*> ReachableItems;
        const auto CanSupply=[&](const FItemAmount& Row)
        {
            return UnknownOrRaw(Row.ItemClass.Get()) || ReachableItems.Contains(Row.ItemClass.Get());
        };

        bool Changed=true;
        while (Changed)
        {
            Changed=false;
            for (const auto& Route:Routes)
            {
                const bool Available=(Route.NormalTier>=0 && Route.NormalTier<=MaxTier) ||
                    Algo::AnyOf(Route.RequiredShipments,[&](FName Id){return ReachableOrders.Contains(Id);});
                if (!Available || !Algo::AllOf(Route.Ingredients,CanSupply)) continue;
                for (const auto& Product:Route.Products)
                    if (Product.ItemClass && !ReachableItems.Contains(Product.ItemClass.Get()))
                    {
                        ReachableItems.Add(Product.ItemClass.Get());
                        Changed=true;
                    }
            }
            for (const auto& Order:Profile.Orders)
            {
                if (ReachableOrders.Contains(Order.Id) || !Algo::AllOf(Order.Cost,CanSupply)) continue;
                if (PhaseManager && Order.NativePhase.Get() &&
                    PhaseManager->GetGamePhaseIndexFromGamePhase(Order.NativePhase.Get())>LastPhase) continue;
                if (!Algo::AllOf(Order.Prerequisites,[&](FName Id){return ReachableOrders.Contains(Id);})) continue;
                ReachableOrders.Add(Order.Id);
                Changed=true;
            }
        }
        return ReachableItems;
    };

    const auto ReportUnavailable=[&](const FItemAmount& Item,const TSet<UClass*>& Supply,const FString& Label)
    {
        if (!UnknownOrRaw(Item.ItemClass.Get()) && !Supply.Contains(Item.ItemClass.Get()))
            Errors.Add(FString::Printf(TEXT("%s cannot reach a known supply of %s. Check recipe unlocks and ingredients."),
                *Label,*GetNameSafe(Item.ItemClass.Get())));
    };
    if (!Profile.Orders.IsEmpty())
    {
        const auto Supply=Resolve(MAX_int32,MAX_int32);
        for (const auto& Order:Profile.Orders)
            if (!Completed.Contains(Order.Id))
                for (const auto& Item:Order.Cost)
                    ReportUnavailable(Item,Supply,Order.Id.ToString());
    }
    if (!PhaseManager) return;
    auto* Current=PhaseManager->GetCurrentGamePhase();
    const int32 CurrentIndex=Current?PhaseManager->GetGamePhaseIndexFromGamePhase(Current):INDEX_NONE;
    for (const auto& Bill:Profile.NativeBills)
    {
        auto* Phase=Bill.Phase.Get();
        if (!Phase) continue;
        const int32 Index=PhaseManager->GetGamePhaseIndexFromGamePhase(Phase);
        if (Index<=CurrentIndex) continue;
        int32 LastTier=0;
        for (int32 Tier=1;Tier<=9;++Tier)
            if (auto* TierPhase=PhaseManager->GetGamePhaseFromTechTier(Tier))
                if (PhaseManager->GetGamePhaseIndexFromGamePhase(TierPhase)<Index)
                    LastTier=Tier;
        const auto Supply=Resolve(LastTier,Index-1);
        for (const auto& Item:Bill.Cost)
            ReportUnavailable(Item,Supply,Phase->mDisplayName.ToString());
    }
}

bool AOutpostWorldState::ApplyProgressionProfile(FName ProfileId, TArray<FString>& Errors)
{
    const auto* Profile = Profiles.Find(ProfileId);
    if (!Profile)
    {
        Errors = {TEXT("The server has no progression profile with that ID.")};
        return false;
    }
    return SetProgression(ProfileOwners.FindChecked(ProfileId), *Profile->Get(), Errors);
}

bool AOutpostWorldState::ApplyCustomProgression(const TArray<FOutpostTierAssignment>& Tiers,
    const TArray<FOutpostOrder>& Orders, TArray<FString>& Errors)
{
    auto* Profile = NewObject<UOutpostProfile>(this);
    Profile->Id = TEXT("factoryoutpost.progression.custom");
    Profile->Tiers = Tiers;
    Profile->Orders = Orders;
    return SetProgression(TEXT("factoryoutpost"), *Profile, Errors);
}

bool AOutpostWorldState::ApplyProgressionDefinition(const FOutpostProfileSelection& Definition,TArray<FString>& Errors)
{
    auto* Profile=NewObject<UOutpostProfile>(this);
    Profile->Id=TEXT("factoryoutpost.progression.custom");
    Profile->Tiers=Definition.Tiers;
    Profile->Orders=Definition.Orders;
    Profile->NativeBills=Definition.NativeBills;
    return SetProgression(TEXT("factoryoutpost"),*Profile,Errors);
}

bool AOutpostWorldState::SetProgression(FName ProviderId, const UOutpostProfile& Profile,
    TArray<FString>& Errors, bool bPreview, bool bNotify)
{
    Errors.Reset();
    const auto* Active=UOutpostProviderLibrary::Active(this);
    if (!PreparingProvider && ((Active && Active->Progression) || UOutpostCampaignSite::HasRecipeProvider(this) || !SupportsWorldPlan()))
    {
        Errors.Add(TEXT("The selected plan owns or has blocked progression."));
        return false;
    }
    if (!HasAuthority() || SaveSchema != 1 || SubmittingOrder || ApplyingRules)
    {
        Errors.Add(TEXT("Progression settings require the world authority and a supported save."));
        return false;
    }
    if (Profile.Tiers.Num() > 1024 || Profile.Orders.Num() > 128)
    {
        Errors.Add(TEXT("The profile exceeds the supported number of tiers or orders."));
        return false;
    }
    if (!Profile.Validate(Errors)) return false;
    const auto* Registry=GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
    const auto* Policy=PreparingProvider && Registry?Registry->Pending.Get():Active;
    FString DeliveryError;
    if (!OutpostPolicy::ValidateDelivery(Policy,Profile,GetBuildingProfile() &&
        GetBuildingProfile()->IsFeatureEnabled(EOutpostFeature::ManualDelivery),CompletedOrders,DeliveryError))
    {
        Errors.Add(DeliveryError);
        return false;
    }
    TGuardValue<bool> Guard(ApplyingRules, true);
    for (const FName Provider : Profile.RequiredProviders)
        if (!ProviderVersions.Contains(Provider))
            Errors.Add(FString::Printf(TEXT("Missing required provider %s."), *Provider.ToString()));

    auto* GameState=GetWorld()->GetGameState<AFGGameState>();
    auto* Schematics=GameState?GameState->GetSchematicManager():nullptr;
    TArray<TSubclassOf<UFGSchematic>> Installed;
    if (Schematics) Schematics->GetAllSchematics(Installed);
#if WITH_EDITOR
    // The editor SDK's native enumeration is stubbed. The offline commandlet
    // populates the fixture manager's real member using stock schematic classes.
    if (Schematics && Installed.IsEmpty() && IsRunningCommandlet())
        if (const auto* Field=FindFProperty<FArrayProperty>(Schematics->GetClass(),TEXT("mAllSchematics")))
            Installed=*Field->ContainerPtrToValuePtr<TArray<TSubclassOf<UFGSchematic>>>(Schematics);
#endif
    for (const auto& Assignment : Profile.Tiers)
    {
        auto* Schematic = Assignment.Schematic.LoadSynchronous();
        if (!Schematic || !Installed.Contains(Schematic) || UFGSchematic::GetType(Schematic) != ESchematicType::EST_Milestone)
            Errors.Add(FString::Printf(TEXT("Unknown milestone %s."), *Assignment.Schematic.ToString()));
        else if (Assignment.Tier > 9 || !FindFProperty<FIntProperty>(UFGSchematic::StaticClass(), TEXT("mTechTier")))
            Errors.Add(TEXT("The assigned milestone tier is unsupported."));
        else if (Schematics->IsSchematicPurchased(Schematic) && Assignment.Tier!=UFGSchematic::GetTechTier(Schematic)
            && !(PreparingProvider && ProgressionSelection.Tiers.ContainsByPredicate([&](const auto& Saved)
            {return Saved.Schematic==Assignment.Schematic && Saved.Tier==Assignment.Tier;})))
            Errors.Add(FString::Printf(TEXT("Keep the tier of purchased milestone %s."), *Assignment.Schematic.ToString()));
    }
    if (Schematics)
        for (const auto& Previous : OriginalSchematicTiers)
            if (Previous.Key && Schematics->IsSchematicPurchased(Previous.Key) &&
                Previous.Value!=UFGSchematic::GetTechTier(Previous.Key) &&
                !Profile.Tiers.ContainsByPredicate([&](const auto& Row){return Row.Schematic.Get()==Previous.Key;}))
                Errors.Add(FString::Printf(TEXT("Keep the tier of purchased milestone %s."), *GetNameSafe(Previous.Key.Get())));

    const auto* Phases=GameState?GameState->GetGamePhaseManager():nullptr;
    for (const auto& Order : Profile.Orders)
    {
        if (Order.Cost.Num()>64 || Order.Prerequisites.Num()>128 || Order.Unlocks.Num()>64 || Order.Movements.Num()>8)
            Errors.Add(FString::Printf(TEXT("Order %s exceeds the definition limits."), *Order.Id.ToString()));
        if (!Order.RecipeUnlocks.IsEmpty() && (!PreparingProvider || Order.RecipeUnlocks.Num()>64))
            Errors.Add(TEXT("Direct recipe rewards require a selected typed provider."));
        for (const auto& Required:Order.RequiredSchematics)
            if (!Installed.Contains(Required.LoadSynchronous())) Errors.Add(TEXT("Missing prerequisite milestone."));
        for (const auto& Unlock:Order.RecipeUnlocks)
            if (!Unlock.LoadSynchronous() || !AFGRecipeManager::Get(GetWorld()) ||
                !AFGRecipeManager::Get(GetWorld())->GetAllRecipes().Contains(Unlock.Get()))
                Errors.Add(TEXT("Missing installed recipe reward."));
        TSet<UClass*> SeenUnlocks;
        for (const auto& Unlock : Order.Unlocks)
        {
            auto* Schematic = Unlock.LoadSynchronous();
            if (!Schematic || !Installed.Contains(Schematic) || UFGSchematic::GetIsPlayerSpecific(Schematic)
                || SeenUnlocks.Contains(Schematic))
                Errors.Add(FString::Printf(TEXT("Order %s has an invalid or duplicated world unlock."), *Order.Id.ToString()));
            SeenUnlocks.Add(Schematic);
        }
        if (!Order.NativePhase.IsNull())
        {
            auto* Required = Order.NativePhase.LoadSynchronous();
            if (!Required || !Phases || Phases->GetGamePhaseIndexFromGamePhase(Required) < 0)
                Errors.Add(FString::Printf(TEXT("Order %s requires an unavailable native phase."), *Order.Id.ToString()));
        }
    }
    for (FName Completed : CompletedOrders)
    {
        const auto Match = [Completed](const FOutpostOrder& Order) { return Order.Id == Completed; };
        const auto* Old = ProgressionSelection.Orders.FindByPredicate(Match);
        const auto* New = Profile.Orders.FindByPredicate(Match);
        if (!Old || !New || !FOutpostOrder::StaticStruct()->CompareScriptStruct(Old, New, PPF_None))
            Errors.Add(FString::Printf(TEXT("Keep the paid definition of %s. Give a revised order a new ID."), *Completed.ToString()));
    }
    if (!Errors.IsEmpty()) return false;
    if (!ValidateNativeBills(Profile,Errors)) return false;
    ValidateProductionDependencies(GetWorld(),Profile,CompletedOrders,Errors);
    if (!Errors.IsEmpty()) return false;
    if (bPreview) return true;

    FOutpostProfileSelection Selection;
    Selection.Capture(ProviderId, Profile);
    StoreProgressionSelection(Selection);
    if (bNotify) NotifySettingsCommitted();
    return true;
}

void AOutpostWorldState::StoreProgressionSelection(const FOutpostProfileSelection& Selection)
{
    ProgressionSelection = Selection;
    UpdateSchematicTiers();
    UpdateNativeBills();
}

void AOutpostWorldState::RestoreSchematicTiers()
{
    if (const auto* Tier = FindFProperty<FIntProperty>(UFGSchematic::StaticClass(), TEXT("mTechTier")))
        for (const auto& Entry : OriginalSchematicTiers)
            if (Entry.Key && Tier->GetPropertyValue_InContainer(Entry.Key->GetDefaultObject())==AppliedTiers.FindRef(Entry.Key.Get()))
                Tier->SetPropertyValue_InContainer(Entry.Key->GetDefaultObject(), Entry.Value);
    AppliedTiers.Reset();
    OriginalSchematicTiers.Reset();
}

void AOutpostWorldState::UpdateSchematicTiers()
{
    RestoreSchematicTiers();
    if (SaveSchema != 1 || ProgressionSelection.Tiers.IsEmpty()) return;
    const auto* Tier = FindFProperty<FIntProperty>(UFGSchematic::StaticClass(), TEXT("mTechTier"));
    if (!Tier) return;
    for (const auto& Assignment : ProgressionSelection.Tiers)
        if (auto* Class = Assignment.Schematic.LoadSynchronous())
        {
            auto* Defaults = Class->GetDefaultObject<UFGSchematic>();
            OriginalSchematicTiers.Add(Class, Tier->GetPropertyValue_InContainer(Defaults));
            Tier->SetPropertyValue_InContainer(Defaults, Assignment.Tier);
            AppliedTiers.Add(Class,Assignment.Tier);
        }
}

bool AOutpostWorldState::SubmitOrder(FName OrderId, AFGCharacterPlayer* Player, TArray<FString>& Errors)
{
    Errors.Reset();
    const auto* Active=UOutpostProviderLibrary::Active(this);
    if (!SupportsWorldPlan() || (UOutpostCampaignSite::HasRecipeProvider(this) && (!Active || !Active->Progression)))
    {
        Errors.Add(TEXT("This plan does not accept Outpost orders."));
        return false;
    }
    if (!HasAuthority() || SaveSchema != 1 || ApplyingRules || SubmittingOrder || !IsValid(Player)
        || Player->GetWorld() != GetWorld() || !IsValid(Player->GetInventory()))
    {
        Errors.Add(TEXT("A player in this world must submit the shipment."));
        return false;
    }
    TGuardValue<bool> Guard(SubmittingOrder, true);
    const auto* Order = ProgressionSelection.Orders.FindByPredicate(
        [OrderId](const FOutpostOrder& Candidate) { return Candidate.Id == OrderId; });
    if (!Order || CompletedOrders.Contains(OrderId))
    {
        Errors.Add(TEXT("The shipment is unknown or already delivered."));
        return false;
    }
    if (!GetBuildingProfile() || !GetBuildingProfile()->IsFeatureEnabled(EOutpostFeature::ManualDelivery))
    {
        Errors.Add(TEXT("Manual shipment delivery is disabled."));
        return false;
    }
    for (FName Prerequisite : Order->Prerequisites)
        if (!CompletedOrders.Contains(Prerequisite))
            Errors.Add(FString::Printf(TEXT("Complete %s first."), *Prerequisite.ToString()));

    if (!Order->NativePhase.IsNull())
    {
        auto* Phases = AFGGamePhaseManager::Get(GetWorld());
        auto* Required = Order->NativePhase.LoadSynchronous();
        if (!Phases || !Required || !Phases->GetCurrentGamePhase()
            || Phases->GetGamePhaseIndexFromGamePhase(Required) < 0
            || Phases->GetGamePhaseIndexFromGamePhase(Phases->GetCurrentGamePhase()) <
               Phases->GetGamePhaseIndexFromGamePhase(Required))
            Errors.Add(TEXT("The required Project Assembly phase has not been reached."));
    }

    FGuid DeliverySite;
    AActor* DeliveryActor=nullptr;
    const auto CarrierReady=[](AActor* Actor)
    {
        auto* Building=Cast<AFGBuildable>(Actor);
        if (!IsValid(Building) || Building->IsActorBeingDestroyed() || Building->GetIsDismantled()) return false;
        const auto* Carrier=Building->FindComponentByClass<UOutpostCarrierComponent>();
        return IsValid(Carrier) && Carrier->IsModelReady() && !Carrier->IsBeingRemoved();
    };
    auto* Controller=Cast<APlayerController>(Player->GetController());
    if (!Controller || UOutpostProviderLibrary::Control(this,Order->DeliverAtHub)==EOutpostControl::Disabled)
    { Errors.Add(TEXT("Shipment terminal disabled.")); return false; }
    double Closest = FMath::Square(650.);
    for (const auto& Site : Sites)
    {
        AActor* Destination = Order->DeliverAtHub ? static_cast<AActor*>(Site.Hub.Get()) : static_cast<AActor*>(Site.Rift.Get());
        if (!Destination && Site.Foundation) Destination=Site.Foundation;
        if (!IsValid(Destination) || Destination->IsActorBeingDestroyed()) continue;
        if (Site.Foundation && (!IsValid(Site.Foundation->SharedSite) || Site.Foundation->SharedSite->IsRetired() ||
            (!Order->DeliverAtHub && Site.Foundation->SharedSite->GetInstallationStage()<1))) continue;
        if (!Site.Foundation && !CarrierReady(Destination)) continue;
        const auto Frame=FTransform(FVector(0,0,135.))*Destination->GetActorTransform();
        if (AOutpostCampaignFoundation::TargetTerminal(Controller,Frame,true)!=(Order->DeliverAtHub?1:2)) continue;
        const auto Screen=Frame.TransformPosition(Order->DeliverAtHub?FVector(2181,-356,198):FVector(-3379,-592,193));
        const double Distance=FVector::DistSquared(Player->GetActorLocation(),Screen);
        if (Distance < Closest)
        {
            Closest = Distance;
            DeliverySite = Site.Id;
            DeliveryActor = Destination;
        }
    }
    if (!DeliverySite.IsValid())
        Errors.Add(Order->DeliverAtHub ? TEXT("Stand near the Outpost to submit this shipment.") : TEXT("Stand near the Rift to submit this shipment."));

    auto* Inventory = Player->GetInventory();
    auto* Schematics = AFGSchematicManager::Get(GetWorld());
    for (const auto& Required:Order->RequiredSchematics)
        if (!Schematics || !Required.LoadSynchronous() || !Schematics->IsSchematicPurchased(Required.Get()))
            Errors.Add(TEXT("Complete the required milestone before delivery."));
    auto* Recipes=AFGRecipeManager::Get(GetWorld());
    TArray<TSubclassOf<UFGRecipe>> NewRecipes;
    for (const auto& R:Order->RecipeUnlocks)
    {
        if (!Recipes || !R.LoadSynchronous() || !Recipes->GetAllRecipes().Contains(R.Get()))
            Errors.Add(TEXT("Recipe reward is unavailable."));
        else if (!Recipes->GetAllAvailableRecipes().Contains(R.Get())) NewRecipes.AddUnique(R.Get());
    }
    TArray<TSubclassOf<UFGSchematic>> Rewards;
    for (const auto& Unlock : Order->Unlocks)
    {
        auto* Schematic = Unlock.LoadSynchronous();
        if (!Schematics || !Schematic)
            Errors.Add(FString::Printf(TEXT("Unavailable unlock %s."), *Unlock.ToString()));
        else if (!Schematics->IsSchematicPurchased(Schematic))
        {
            if (!Schematics->CanGiveAccessToSchematic(Schematic))
                Errors.Add(FString::Printf(TEXT("The prerequisites for unlock %s are incomplete."), *Unlock.ToString()));
            else Rewards.Add(Schematic);
        }
    }
    for (const auto& Cost : Order->Cost)
        if (Inventory->GetNumItems(Cost.ItemClass) < Cost.Amount)
            Errors.Add(FString::Printf(TEXT("Missing %d x %s."), Cost.Amount - Inventory->GetNumItems(Cost.ItemClass),
                *GetNameSafe(Cost.ItemClass.Get())));
    if (!Errors.IsEmpty()) return false;

    // A HUB and its standalone Rift have separate site IDs. Never charge
    // against one site and give the movement to the next actor to stream in.
    const int32 Terminal=Sites.IndexOfByPredicate([&](const auto& S){ return S.Id==DeliverySite; });
    if (Terminal==INDEX_NONE) { Errors.Add(TEXT("Delivery terminal unavailable.")); return false; }
    FGuid MotionId;
    AActor* Hardware=nullptr;
    int32 Goal=CustomVisualStage;
    if (!Order->Movements.IsEmpty())
    {
        const bool Combined=Sites[Terminal].Foundation!=nullptr;
        const int32 Index=OutpostOrders::MotionSite(Terminal,Combined,Order->DeliverAtHub,Sites.Num(),
            [&](int32 I){ return Sites[I].Rift!=nullptr || Sites[I].RiftIdentity.IsBound(); });
        if (Index<0)
        {
            Errors.Add(Index==OutpostOrders::Ambiguous ? TEXT("More than one Rift is bound to this world.") :
                TEXT("Build the Rift before delivering this movement order."));
            return false;
        }
        const auto& Site=Sites[Index];
        MotionId=Site.Id;
        Hardware=Combined?static_cast<AActor*>(Site.Foundation.Get()):static_cast<AActor*>(Site.Rift.Get());
        if (!IsValid(Hardware) || Hardware->IsActorBeingDestroyed() ||
            (!Combined && (!CarrierReady(Hardware) || !Site.Visual.Serial)))
        {
            Errors.Add(TEXT("Wait for the Rift to be loaded and ready before paying."));
            return false;
        }
        for (int32 Motion:Order->Movements) Goal=FMath::Max(Goal,Motion);
        const int32 Pose=Combined?Goal:RiftTarget(Goal,Site.Visual.ToStage);
        FString Obstruction;
        if (!UOutpostLayoutLibrary::CanSettle(Hardware,Pose,Obstruction))
        {
            Errors.Add(TEXT("Clear the destination before paying: ")+Obstruction);
            return false;
        }
    }

    // Inventory callbacks may run synchronously. Reacquire the site by ID
    // after debiting, before the first irreversible grant or notification.
    TArray<FInventoryStack> Removed;
    const FVector RefundLocation=Player->GetActorLocation();
    const auto Current=[&](){return IsValid(Player) && IsValid(Inventory) && Player->GetInventory()==Inventory;};
    const bool Paid=OutpostOrders::Debit<FInventoryStack>(*Inventory,Order->Cost,Removed,Current);
    auto* Site=MotionId.IsValid()?Sites.FindByPredicate([&](const auto& S){return S.Id==MotionId;}):nullptr;
    const bool Ready=!Hardware || (Site && IsValid(Hardware) && !Hardware->IsActorBeingDestroyed() &&
        ((Site->Foundation.Get()==Hardware && IsValid(Site->Foundation->SharedSite) && !Site->Foundation->SharedSite->IsRetired()) ||
         (Site->Rift.Get()==Hardware && Site->Visual.Serial && CarrierReady(Hardware))));
    const bool TerminalReady=IsValid(DeliveryActor) && !DeliveryActor->IsActorBeingDestroyed() &&
        Sites.ContainsByPredicate([&](const auto& S)
        {
            if (S.Id!=DeliverySite) return false;
            if (S.Foundation) return S.Foundation.Get()==DeliveryActor && IsValid(S.Foundation->SharedSite) &&
                !S.Foundation->SharedSite->IsRetired();
            return CarrierReady(DeliveryActor) &&
                (Order->DeliverAtHub?S.Hub.Get()==DeliveryActor:S.Rift.Get()==DeliveryActor);
        });
    const bool RewardsReady=(NewRecipes.IsEmpty() || IsValid(Recipes)) &&
        (Rewards.IsEmpty() || (IsValid(Schematics) && Algo::AllOf(Rewards,[&](const auto& Reward)
        { return Schematics->IsSchematicPurchased(Reward) || Schematics->CanGiveAccessToSchematic(Reward); })));
    if (!Paid || !Ready || !TerminalReady || !RewardsReady || !SupportsWorldPlan())
    {
        TArray<FInventoryStack> Overflow;
        OutpostOrders::Refund(Removed,Overflow,[&](const FInventoryStack& Stack)
        {
            return Current() && !Inventory->IsLocked()?Inventory->AddStack(Stack,true):0;
        });
        if (!Overflow.IsEmpty())
            FDismantleHelpers::DropRefundOnGroundNoActor(GetWorld(),RefundLocation,nullptr,Overflow,IsValid(Player)?Player:nullptr);
        Errors.Add(Overflow.IsEmpty()?TEXT("Shipment cancelled. Check the inventory, installation and reward prerequisites."):
            TEXT("Shipment cancelled. Check the refund crate near the delivery point."));
        return false;
    }

    CompletedOrders.Add(OrderId);
    CustomVisualStage=Goal;
    if (Site && Site->Foundation)
        Site->Foundation->SharedSite->SetInstallationStage(Goal,GetWorld()->GetTimeSeconds());
    else if (Site)
        Site->Visual.RequestedMovements.Append(Order->Movements);
    for (const auto& Reward : Rewards)
    {
        if (!Schematics->IsSchematicPurchased(Reward)) Schematics->GiveAccessToSchematic(Reward, Player);
    }
    if (Recipes && !NewRecipes.IsEmpty()) Recipes->AddAvailableRecipes(NewRecipes);
    ForceNetUpdate();
    OnOrderCommitted.Broadcast(OrderId, DeliverySite);
    if (auto* Plan=GetWorld()->GetSubsystem<UOutpostPlan>())
    {
        FOutpostCommittedEvent Event;
        Event.Id=OrderId;
        Event.Source=DeliverySite;
        Event.Transaction=FGuid::NewGuid();
        Plan->PublishCommitted(Event);
    }
    return true;
}
