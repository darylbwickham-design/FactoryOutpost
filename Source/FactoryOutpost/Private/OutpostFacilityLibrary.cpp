#include "OutpostFacilityLibrary.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableCalendar.h"
#include "Buildables/FGBuildableGenerator.h"
#include "FGInventoryComponent.h"
#include "FGPowerConnectionComponent.h"

static TArray<TPair<EOutpostFeature, AFGBuildable*>> OutpostFacilities(AFGBuildableTradingPost* Hub)
{
    TArray<TPair<EOutpostFeature, AFGBuildable*>> Children = {
        {EOutpostFeature::CraftBench, Hub->mWorkBench},
        {EOutpostFeature::Storage, Hub->mStorage},
        {EOutpostFeature::Locker, Hub->mLocker},
        {EOutpostFeature::Toilet, Hub->mPioneerPotty},
        {EOutpostFeature::Calendar, Hub->mCalendar},
        {EOutpostFeature::MiniGame, Hub->mMiniGame}
    };
    for (const auto& Generator : Hub->mGenerators)
        Children.Add(TPair<EOutpostFeature, AFGBuildable*>(EOutpostFeature::BiomassPower, Generator.Get()));
    return Children;
}

bool UOutpostFacilityLibrary::ValidateFacilityOverrides(AFGBuildableTradingPost* Hub,
    const UOutpostProfile* Profile, TArray<FString>& Errors)
{
    Errors.Reset();
    if (!Hub || !Hub->HasAuthority()) { Errors.Add(TEXT("A server-owned HUB is required.")); return false; }
    if (!Profile || !Profile->Validate(Errors)) return false;
    const auto Children = OutpostFacilities(Hub);
    for (const auto& Child : Children)
    {
        if (!Child.Value || Profile->IsFeatureEnabled(Child.Key)) continue;
        if (!Child.Value->GetInteractingPlayers().IsEmpty())
            Errors.Add(TEXT("Close the facility before disabling it."));
        TArray<UFGInventoryComponent*> Inventories;
        Child.Value->GetComponents(Inventories);
        for (const auto* Inventory : Inventories)
            if (!Inventory->IsEmpty()) Errors.Add(TEXT("Empty the facility inventory before disabling it."));
        TArray<UFGPowerConnectionComponent*> Wires;
        Child.Value->GetComponents(Wires);
        for (const auto* Wire : Wires)
            if (Wire->GetNumConnections()>0 || Wire->GetNumHiddenConnections()>0) Errors.Add(TEXT("Disconnect facility power before disabling it."));
    }
    return Errors.IsEmpty();
}

bool UOutpostFacilityLibrary::ApplyFacilityOverrides(AFGBuildableTradingPost* Hub,
    const UOutpostProfile* Profile, TArray<FString>& Errors)
{
    if (!ValidateFacilityOverrides(Hub, Profile, Errors)) return false;
    RefreshFacilityPresentation(Hub, Profile);
    return true;
}

void UOutpostFacilityLibrary::RefreshFacilityPresentation(AFGBuildableTradingPost* Hub, const UOutpostProfile* Profile)
{
    if (!Hub || !Profile) return;
    const auto Children = OutpostFacilities(Hub);
    const FName DisabledTag(TEXT("FactoryOutpost.Disabled"));
    const FName HiddenTag(TEXT("FactoryOutpost.WasHidden"));
    const FName CollisionTag(TEXT("FactoryOutpost.HadCollision"));
    const FName PausedTag(TEXT("FactoryOutpost.WasPaused"));
    const bool HasOverrides = Children.ContainsByPredicate([&](const auto& Child)
        { return Child.Value && (!Profile->IsFeatureEnabled(Child.Key) || Child.Value->Tags.Contains(DisabledTag)); });
    if (!HasOverrides) return;
    bool Restored=false;
    for (const auto& Child : Children)
    {
        if (!Child.Value || !Child.Value->Tags.Contains(DisabledTag) || !Profile->IsFeatureEnabled(Child.Key)) continue;
        Restored=true;
        TInlineComponentArray<UFGPowerConnectionComponent*> Power(Child.Value);
        for (auto* Wire:Power)
            if (Wire->ComponentTags.Remove(DisabledTag) && !Wire->IsRegistered()) Wire->RegisterComponent();
        // Restore the state we changed, then let native upgrade visibility resolve again.
        Child.Value->SetBuildableHiddenInGame(Child.Value->Tags.Contains(HiddenTag));
        Child.Value->SetActorEnableCollision(Child.Value->Tags.Contains(CollisionTag));
        if (Hub->HasAuthority())
            if (auto* Factory = Cast<AFGBuildableFactory>(Child.Value))
                Factory->SetIsProductionPaused(Child.Value->Tags.Contains(PausedTag));
        Child.Value->Tags.Remove(DisabledTag);
        Child.Value->Tags.Remove(HiddenTag);
        Child.Value->Tags.Remove(CollisionTag);
        Child.Value->Tags.Remove(PausedTag);
    }
    if (Restored) Hub->UpdateSubBuildingsVisibility();
    for (const auto& Child : Children)
    {
        if (!Child.Value || Profile->IsFeatureEnabled(Child.Key)) continue;
        if (Child.Value->Tags.Contains(DisabledTag))
        {
            if (!Child.Value->IsHidden()) Child.Value->SetBuildableHiddenInGame(true);
            if (Child.Value->GetActorEnableCollision()) Child.Value->SetActorEnableCollision(false);
            continue;
        }
        TInlineComponentArray<UFGPowerConnectionComponent*> Power(Child.Value);
        for (auto* Wire:Power)
            if (Wire->IsRegistered() && !Wire->GetNumConnections() && !Wire->GetNumHiddenConnections())
            {
                Wire->ComponentTags.AddUnique(DisabledTag);
                Wire->UnregisterComponent();
            }
        Child.Value->Tags.AddUnique(DisabledTag);
        if (Child.Value->IsHidden()) Child.Value->Tags.AddUnique(HiddenTag);
        if (Child.Value->GetActorEnableCollision()) Child.Value->Tags.AddUnique(CollisionTag);
        if (Hub->HasAuthority())
            if (auto* Factory = Cast<AFGBuildableFactory>(Child.Value))
            {
                if (Factory->IsProductionPaused()) Child.Value->Tags.AddUnique(PausedTag);
                Factory->SetIsProductionPaused(true);
            }
        Child.Value->SetBuildableHiddenInGame(true);
        Child.Value->SetActorEnableCollision(false);
    }
}
