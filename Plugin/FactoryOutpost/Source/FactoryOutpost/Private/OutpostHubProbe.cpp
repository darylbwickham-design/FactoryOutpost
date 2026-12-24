#include "OutpostWorldSubsystem.h"
#include "Dom/JsonObject.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "FGSchematicManager.h"
#include "FGSchematic.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGWorkBench.h"
#include "FGRecipe.h"
#include "EngineUtils.h"

bool UOutpostWorldSubsystem::CaptureHubFixture(TSharedRef<FJsonObject> Report)
{
    if (HubFixtureComplete)
    {
        Report->SetArrayField(TEXT("hubUpgradeChecks"),HubChecks);
        Report->SetBoolField(TEXT("hubUpgradeAndShipPassed"),HubFixturePassed);
        Report->SetBoolField(TEXT("nativeShipDepartedAndReturned"),HubShipDeparted);
        Report->SetBoolField(TEXT("integratedBenchCraftPassed"),HubBenchPassed);
        return false;
    }
    auto* World=GetWorld();
    auto* Manager=AFGSchematicManager::Get(World);
    auto* Controller=World->GetFirstPlayerController();
    auto* Player=Controller?Cast<AFGCharacterPlayer>(Controller->GetPawn()):nullptr;
    auto* Inventory=Player?Player->GetInventory():nullptr;
    AFGBuildableTradingPost* Hub=nullptr;
    for (TActorIterator<AFGBuildableTradingPost> It(World);It;++It) {Hub=*It;break;}
    if (HubFixtureStartedAt==0.f) HubFixtureStartedAt=World->GetTimeSeconds();
    const bool TimedOut=World->GetTimeSeconds()-HubFixtureStartedAt>900.f;
    Report->SetArrayField(TEXT("hubUpgradeChecks"),HubChecks);
    Report->SetBoolField(TEXT("hubFixtureTimedOut"),TimedOut);
    if (!Manager || !Inventory || !Hub) return !TimedOut;
    auto* Types=StaticEnum<ESchematicType>();
    const auto TutorialType=static_cast<ESchematicType>(Types->GetValueByNameString(TEXT("EST_Tutorial")));
    const auto MilestoneType=static_cast<ESchematicType>(Types->GetValueByNameString(TEXT("EST_Milestone")));
    TArray<TSharedPtr<FJsonValue>> TypeNames;
    for (int32 I=0;I<Types->NumEnums();++I)
        TypeNames.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s=%lld"),*Types->GetNameStringByIndex(I),Types->GetValueByIndex(I))));
    Report->SetArrayField(TEXT("nativeSchematicTypes"),TypeNames);
    if (!HubBenchAttempted && Hub->IsTradingPostComplete() && Hub->mWorkBench)
    {
        HubBenchAttempted=true;
        auto* Bench=Hub->mWorkBench->FindComponentByClass<UFGWorkBench>();
        auto* Recipe=LoadClass<UFGRecipe>(nullptr,TEXT("/Game/FactoryGame/Recipes/Constructor/Recipe_IronPlate.Recipe_IronPlate_C"));
        if (Bench && Recipe && !Bench->GetWorkBenchUser())
        {
            const auto Products=UFGRecipe::GetProducts(Recipe);
            const auto Ingredients=UFGRecipe::GetIngredients(World,Recipe);
            bool Funded=!Products.IsEmpty() && !Ingredients.IsEmpty();
            for (const auto& Cost:Ingredients)
            {
                const int32 Missing=FMath::Max(0,Cost.Amount-Inventory->GetNumItems(Cost.ItemClass));
                Funded &= Inventory->AddStack(FInventoryStack(Missing,Cost.ItemClass),true)==Missing;
            }
            TArray<int32> Before;
            for (const auto& Product:Products) Before.Add(Inventory->GetNumItems(Product.ItemClass));
            auto* PreviousInventory=Bench->GetInventory();
            const auto PreviousRecipe=Bench->GetCurrentRecipe();
            Bench->SetInventory(Inventory); Bench->SetWorkBenchUser(Player); Bench->SetRecipe(Recipe);
            if (Funded && Bench->CanProduce(Recipe,Inventory)) Bench->Produce(Bench->GetCurrentDuration()+1.f);
            HubBenchPassed=Funded;
            for (int32 I=0;I<Products.Num();++I)
                HubBenchPassed &= Inventory->GetNumItems(Products[I].ItemClass)==Before[I]+Products[I].Amount;
            Bench->SetWorkBenchUser(nullptr); Bench->SetInventory(PreviousInventory); Bench->SetRecipe(PreviousRecipe);
        }
    }
    Report->SetBoolField(TEXT("integratedBenchCraftPassed"),HubBenchPassed);
    if (HubPendingSchematic)
    {
        const bool Purchased=Manager->IsSchematicPurchased(HubPendingSchematic,Controller);
        if (!HubChecks.IsEmpty())
        {
            const auto Check=HubChecks.Last()->AsObject();
            Check->SetBoolField(TEXT("purchased"),Purchased);
            Check->SetNumberField(TEXT("levelAfter"),Hub->GetTradingPostLevel());
            Check->SetBoolField(TEXT("storageVisible"),Hub->mStorage && !Hub->mStorage->IsHidden());
            Check->SetBoolField(TEXT("lockerVisible"),Hub->mLocker && !Hub->mLocker->IsHidden());
            Check->SetBoolField(TEXT("shipAtHub"),Manager->IsShipAtTradingPost());
            Check->SetNumberField(TEXT("returnSeconds"),Manager->GetTimeUntilShipReturn());
        }
        if (HubMilestoneLaunched && !Manager->IsShipAtTradingPost()) HubShipDeparted=true;
        if (!Purchased || !Manager->IsShipAtTradingPost()) return !TimedOut;
        HubPendingSchematic=nullptr;
        if (HubMilestoneLaunched)
        {
            int32 TutorialCount=0;
            for (const auto& Value:HubChecks)
                if (Value->AsObject()->GetStringField(TEXT("schematicTypeName"))==TEXT("EST_Tutorial")) ++TutorialCount;
            HubFixtureComplete=true;
            HubFixturePassed=Hub->IsTradingPostComplete() && HubShipDeparted && HubBenchPassed && TutorialCount==6;
            Report->SetBoolField(TEXT("hubUpgradeAndShipPassed"),HubFixturePassed);
            Report->SetBoolField(TEXT("nativeShipDepartedAndReturned"),HubShipDeparted);
            return false;
        }
    }
    if (TimedOut) return false;
    TArray<TSubclassOf<UFGSchematic>> Available;
    Manager->GetAvailableNonPurchasedSchematicsOfTypes({TutorialType},Available);
    if (Available.IsEmpty() && Hub->IsTradingPostComplete())
    {
        Manager->GetAvailableNonPurchasedSchematicsOfTypes({MilestoneType},Available);
        Available.RemoveAll([](const auto& Class){return UFGSchematic::GetTechTier(Class)>1;});
    }
    Available.Sort([](const auto& A,const auto& B){return A->GetPathName()<B->GetPathName();});
    if (Available.IsEmpty())
    { Report->SetStringField(TEXT("hubFixtureWaiting"),TEXT("No native tutorial or Tier 1 milestone available.")); return true; }
    const auto Schematic=Available[0];
    auto Check=MakeShared<FJsonObject>();
    Check->SetStringField(TEXT("schematic"),Schematic->GetPathName());
    Check->SetNumberField(TEXT("schematicType"),int32(UFGSchematic::GetType(Schematic)));
    Check->SetStringField(TEXT("schematicTypeName"),Types->GetNameStringByValue(int64(UFGSchematic::GetType(Schematic))));
    Check->SetNumberField(TEXT("levelBefore"),Hub->GetTradingPostLevel());
    const bool Active=Manager->SetActiveSchematic(Schematic);
    auto Costs=Manager->GetRemainingCostFor(Schematic);
    bool Funded=Active;
    for (const auto& Cost:Costs)
    {
        const int32 Missing=FMath::Max(0,Cost.Amount-Inventory->GetNumItems(Cost.ItemClass));
        Funded &= Inventory->AddStack(FInventoryStack(Missing,Cost.ItemClass),true)==Missing;
    }
    if (Funded)
    {
        auto Remainder=Costs;
        Manager->PayOffOnSchematic(Schematic,Remainder);
        for (const auto& Cost:Costs)
        {
            const auto* Left=Remainder.FindByPredicate([&](const auto& Row){return Row.ItemClass==Cost.ItemClass;});
            Inventory->Remove(Cost.ItemClass,Cost.Amount-(Left?Left->Amount:0));
        }
    }
    const bool Paid=Funded && Manager->IsSchematicPaidOff(Schematic);
    Check->SetBoolField(TEXT("paid"),Paid);
    if (Paid)
    {
        HubPendingSchematic=Schematic;
        HubMilestoneLaunched=UFGSchematic::GetType(Schematic)==MilestoneType;
        Manager->LaunchShip(Player);
        if (HubMilestoneLaunched && !Manager->IsShipAtTradingPost()) HubShipDeparted=true;
    }
    HubChecks.Add(MakeShared<FJsonValueObject>(Check));
    return Paid;
}
