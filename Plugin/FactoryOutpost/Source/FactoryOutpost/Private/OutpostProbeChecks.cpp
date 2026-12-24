#include "OutpostProbeChecks.h"
#include "OutpostWorldState.h"
#include "OutpostCarrierComponent.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "FGGamePhaseManager.h"
#include "EngineUtils.h"

TSharedRef<FJsonObject> OutpostCheckWorldSettings(UWorld* World)
{
    auto Result = MakeShared<FJsonObject>();
    auto* State = AOutpostWorldState::Get(World);
    AFGBuildableTradingPost* Hub = nullptr;
    AFGBuildableSpaceElevator* Rift = nullptr;
    for (TActorIterator<AFGBuildableTradingPost> It(World); It; ++It)
        if (It->FindComponentByClass<UOutpostCarrierComponent>()) { Hub = *It; break; }
    for (TActorIterator<AFGBuildableSpaceElevator> It(World); It; ++It)
        if (It->FindComponentByClass<UOutpostCarrierComponent>()) { Rift = *It; break; }
    if (!State || !Hub || !Rift) { Result->SetBoolField(TEXT("passed"), false); return Result; }
    TArray<FString> Errors;
    auto* Profile = NewObject<UOutpostProfile>(State);
    Profile->Id = TEXT("factoryoutpost.test.safe");
    for (const auto Feature : {EOutpostFeature::Storage, EOutpostFeature::ManualDelivery})
    {
        FOutpostFeatureRule Rule; Rule.Feature = Feature; Rule.Override = EOutpostOverride::Disabled;
        Profile->Features.Add(Rule);
    }
    FOutpostInputRule Input; Input.InputId = UOutpostLayoutLibrary::GetConveyorAnchors(100.f)[0].Id;
    Input.Override = EOutpostOverride::Disabled; Profile->Inputs.Add(Input);
    bool Passed = State->RegisterProfile(TEXT("factoryoutpost"), Profile, Errors);
    Passed &= State->RegisterProfile(TEXT("factoryoutpost"), Profile, Errors);
    Profile->Features.Reset();
    const bool ConflictRejected = !State->RegisterProfile(TEXT("factoryoutpost"), Profile, Errors);
    Passed &= ConflictRejected;
    Result->SetBoolField(TEXT("conflictingDefinitionRejected"), ConflictRejected);
    const bool Applied = State->ApplyBuildingProfile(TEXT("factoryoutpost.test.safe"), Errors);
    TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(Rift);
    UFGFactoryConnectionComponent::SortComponentList(Ports);
    bool PortsCorrect = Ports.Num() == 6;
    if (PortsCorrect)
        for (int32 I = 0; I < 6; ++I) PortsCorrect &= Ports[I]->IsRegistered() == (I != 0);
    const bool Disabled = Applied && Hub->mStorage && Hub->mStorage->IsHidden() && PortsCorrect
        && State->GetBuildingProfile() && !State->GetBuildingProfile()->IsFeatureEnabled(EOutpostFeature::ManualDelivery);
    Result->SetBoolField(TEXT("explicitOffApplied"), Disabled);
    Passed &= Disabled;
    auto* Controller = World->GetFirstPlayerController();
    auto* Player = Controller ? Cast<AFGCharacterPlayer>(Controller->GetPawn()) : nullptr;
    auto* Inventory = Player ? Player->GetInventory() : nullptr;
    auto* Phases = AFGGamePhaseManager::Get(World);
    bool ManualBlocked = false;
    if (Inventory && Phases)
    {
        TArray<FRemainingPhaseCost> Before, After;
        Phases->GetRemainingPhaseCosts(Before);
        if (!Before.IsEmpty() && Before[0].RemainingCost > 1)
        {
            const auto Item = Before[0].ItemClass;
            const int32 Count = Inventory->GetNumItems(Item);
            const int32 Offered = FMath::Min(10, Before[0].RemainingCost);
            if (Inventory->AddStack(FInventoryStack(Offered, Item), true) == Offered)
            {
                Rift->PayOffFromInventory(Inventory, Inventory->FindFirstIndexWithItemType(Item));
                Phases->GetRemainingPhaseCosts(After);
                ManualBlocked = Inventory->GetNumItems(Item) == Count + Offered
                    && !After.IsEmpty() && After[0].RemainingCost == Before[0].RemainingCost;
                Inventory->Remove(Item, FMath::Max(0, Inventory->GetNumItems(Item) - Count));
            }
        }
    }
    Result->SetBoolField(TEXT("disabledManualPaymentDebitsNothing"), ManualBlocked);
    Passed &= ManualBlocked;
    const bool Restored = State->ApplyBuildingProfile(TEXT("factoryoutpost.vanilla"), Errors)
        && Hub->mStorage && !Hub->mStorage->IsHidden();
    bool PortsRestored = Ports.Num() == 6;
    for (const auto* Port : Ports) PortsRestored &= Port->IsRegistered();
    Result->SetBoolField(TEXT("inheritRestored"), Restored && PortsRestored);
    Passed &= Restored && PortsRestored;
    Passed &= State->GetProgressionSelection().ProfileId == TEXT("factoryoutpost.vanilla");
    Result->SetBoolField(TEXT("passed"), Passed);
    return Result;
}
