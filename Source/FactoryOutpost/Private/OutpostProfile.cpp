#include "OutpostProfile.h"
#include "GameFramework/Actor.h"
#include "FGSchematic.h"
#include "OutpostLayoutLibrary.h"

bool UOutpostProfile::IsInputEnabled(FName InputId) const
{
    static const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
    if (!Anchors.ContainsByPredicate([&](const auto& Anchor) { return Anchor.Id == InputId; })) return false;
    if (!IsFeatureEnabled(EOutpostFeature::ConveyorInputs)) return false;
    for (const auto& Rule : Inputs)
        if (Rule.InputId == InputId && Rule.Override != EOutpostOverride::Inherit)
            return Rule.Override == EOutpostOverride::Enabled;
    return true;
}

bool UOutpostProfile::IsFeatureEnabled(EOutpostFeature Feature) const
{
    for (const auto& Rule : Features)
        if (Rule.Feature == Feature && Rule.Override != EOutpostOverride::Inherit)
            return Rule.Override == EOutpostOverride::Enabled;
    return Feature != EOutpostFeature::LinkedStorage && Feature != EOutpostFeature::SharedDockMarker;
}

bool UOutpostProfile::IsPadEnabled(FName PadId) const
{
    static const auto Anchors=UOutpostLayoutLibrary::GetWorkshopAnchors();
    if (!IsFeatureEnabled(EOutpostFeature::WorkshopPads) ||
        !Anchors.ContainsByPredicate([&](const auto& A){return A.Id==PadId;})) return false;
    const auto* Rule=Pads.FindByPredicate([PadId](const FOutpostPadRule& Entry){return Entry.PadId==PadId;});
    return !Rule || Rule->Enabled;
}

bool UOutpostProfile::AcceptsPadOccupant(FName PadId,const AActor* Occupant) const
{
    if (!IsPadEnabled(PadId) || !IsValid(Occupant)) return false;
    const auto* Rule=Pads.FindByPredicate([PadId](const FOutpostPadRule& Entry){return Entry.PadId==PadId;});
    if (!Rule || Rule->OccupantClass.IsNull()) return true;
    auto* Allowed=Rule->OccupantClass.LoadSynchronous();
    return Allowed && Occupant->IsA(Allowed);
}

bool UOutpostProfile::Validate(TArray<FString>& Errors) const
{
    return ValidatePolicy(Errors,true);
}

bool UOutpostProfile::ValidatePolicy(TArray<FString>& Errors,bool RequireNativeDelivery) const
{
    Errors.Reset();
    if (Orders.Num()>128 || Tiers.Num()>1024 || Inputs.Num()>6 || Pads.Num()>12 || Features.Num()>17)
    { Errors.Add(TEXT("Profile exceeds the supported hardware or progression limits.")); return false; }
    if (Id.IsNone()) Errors.Add(TEXT("Profile needs a stable ID."));
    if (ApiVersion != 1) Errors.Add(TEXT("Unsupported profile API version."));
    if (DefinitionVersion < 1) Errors.Add(TEXT("Profile definition version must be positive."));
    if (!FMath::IsFinite(LinkedStorageRange) || LinkedStorageRange <= 0.f)
        Errors.Add(TEXT("Linked storage range must be finite and positive."));
    TSet<FName> Providers;
    for (FName Provider : RequiredProviders)
    {
        if (Provider.IsNone() || Providers.Contains(Provider)) Errors.Add(TEXT("Provider requirements must be unique non-empty IDs."));
        Providers.Add(Provider);
    }
    TSet<EOutpostFeature> Seen;
    for (const auto& Rule : Features)
    {
        if (!StaticEnum<EOutpostFeature>()->IsValidEnumValue(static_cast<int64>(Rule.Feature))
            || !StaticEnum<EOutpostOverride>()->IsValidEnumValue(static_cast<int64>(Rule.Override)))
            Errors.Add(TEXT("Invalid feature or override value."));
        if (Seen.Contains(Rule.Feature)) Errors.Add(TEXT("Duplicate feature override."));
        Seen.Add(Rule.Feature);
    }
    TSet<FName> InputIds;
    const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
    for (const auto& Rule : Inputs)
    {
        if (!StaticEnum<EOutpostOverride>()->IsValidEnumValue(static_cast<int64>(Rule.Override)))
            Errors.Add(TEXT("Invalid input override value."));
        if (InputIds.Contains(Rule.InputId)) Errors.Add(TEXT("Duplicate input override."));
        if (!Anchors.ContainsByPredicate([&](const auto& Anchor) { return Anchor.Id == Rule.InputId; }))
            Errors.Add(TEXT("Unknown input ID: ") + Rule.InputId.ToString());
        InputIds.Add(Rule.InputId);
    }
    bool AnyInput = false;
    for (const auto& Anchor : Anchors) AnyInput |= IsInputEnabled(Anchor.Id);
    if (RequireNativeDelivery && !IsFeatureEnabled(EOutpostFeature::ManualDelivery)
        && !AnyInput
        && !IsFeatureEnabled(EOutpostFeature::LinkedStorage))
        Errors.Add(TEXT("At least one delivery method must remain enabled."));
    if (!IsFeatureEnabled(EOutpostFeature::RiftCentreSnap) && !IsFeatureEnabled(EOutpostFeature::RiftIndependentPlacement))
        Errors.Add(TEXT("At least one Rift placement option must remain enabled."));
    TSet<FName> PadIds;
    const auto Workshop=UOutpostLayoutLibrary::GetWorkshopAnchors();
    for (const auto& Rule:Pads)
    {
        if (PadIds.Contains(Rule.PadId) || !Workshop.ContainsByPredicate([&](const auto& Anchor){return Anchor.Id==Rule.PadId;}))
            Errors.Add(TEXT("Pad rules require a distinct installed workshop pad ID."));
        PadIds.Add(Rule.PadId);
        if (!Rule.OccupantClass.IsNull() && !Rule.OccupantClass.LoadSynchronous())
            Errors.Add(TEXT("Could not find the class required by a workshop pad."));
    }
    TSet<FSoftObjectPath> Schematics;
    for (const auto& Assignment : Tiers)
    {
        const auto Path = Assignment.Schematic.ToSoftObjectPath();
        if (Path.IsNull()) Errors.Add(TEXT("Tier assignment has no schematic."));
        if (Assignment.Tier < 0) Errors.Add(TEXT("Tier must be non-negative."));
        if (Schematics.Contains(Path)) Errors.Add(TEXT("Schematic assigned more than once."));
        Schematics.Add(Path);
    }
    TSet<bool> BuildTypes;
    for (const auto& Bill:ConstructionBills)
    {
        if (BuildTypes.Contains(Bill.Hub) || Bill.Cost.Num()>64)
            Errors.Add(TEXT("Install at most one custom construction bill per building."));
        BuildTypes.Add(Bill.Hub);
        TSet<UClass*> Items;
        for (const auto& Row:Bill.Cost)
        {
            if (!Row.ItemClass || Row.Amount<=0 || Items.Contains(Row.ItemClass.Get()))
                Errors.Add(TEXT("Construction bill items must be unique and have positive quantities."));
            Items.Add(Row.ItemClass.Get());
        }
    }
    TSet<FSoftObjectPath> BillPhases;
    if (NativeBills.Num()>8) Errors.Add(TEXT("At most eight native shipment bills are supported."));
    for (const auto& Bill:NativeBills)
    {
        const auto Path=Bill.Phase.ToSoftObjectPath();
        if (Path.IsNull() || BillPhases.Contains(Path) || Bill.Cost.IsEmpty() || Bill.Cost.Num()>64)
            Errors.Add(TEXT("Each native bill needs a distinct phase and between one and 64 item types."));
        BillPhases.Add(Path);
        TSet<UClass*> Items;
        for (const auto& Row:Bill.Cost)
        {
            if (!Row.ItemClass || Row.Amount<=0 || Items.Contains(Row.ItemClass.Get()))
                Errors.Add(TEXT("Native bill items must be unique and have positive quantities."));
            Items.Add(Row.ItemClass.Get());
        }
    }
    TMap<FName, int32> ById;
    for (int32 I = 0; I < Orders.Num(); ++I)
    {
        const auto& Order = Orders[I];
        if (Order.Id.IsNone() || ById.Contains(Order.Id))
            Errors.Add(TEXT("Orders require unique stable IDs."));
        ById.Add(Order.Id, I);
        if (Order.Cost.Num()>64 || Order.RequiredSchematics.Num()>128 || Order.RecipeUnlocks.Num()>64 ||
            Order.Prerequisites.Num()>128 || Order.Unlocks.Num()>64 || Order.Movements.Num()>8)
            Errors.Add(TEXT("Order exceeds supported limits."));
        TSet<FSoftObjectPath> SeenGates;
        for (const auto& Gate:Order.RequiredSchematics)
        {
            const auto Path=Gate.ToSoftObjectPath();
            if (Path.IsNull() || SeenGates.Contains(Path) || Order.Unlocks.Contains(Gate))
                Errors.Add(TEXT("Invalid, duplicate or self-granted milestone prerequisite."));
            SeenGates.Add(Path);
        }
        TSet<FSoftObjectPath> SeenRecipes;
        for (const auto& Unlock:Order.RecipeUnlocks)
        {
            const auto Path=Unlock.ToSoftObjectPath();
            if (Path.IsNull() || SeenRecipes.Contains(Path)) Errors.Add(TEXT("Invalid or duplicate recipe reward."));
            SeenRecipes.Add(Path);
        }
        TSet<UClass*> Items;
        for (const auto& Amount : Order.Cost)
        {
            UClass* Item = Amount.ItemClass.Get();
            if (!Item || Amount.Amount <= 0) Errors.Add(Order.Id.ToString() + TEXT(" has an invalid cost."));
            if (Items.Contains(Item)) Errors.Add(Order.Id.ToString() + TEXT(" repeats a cost item."));
            Items.Add(Item);
        }
        for (int32 Movement : Order.Movements)
            if (Movement < 1 || Movement > 8) Errors.Add(Order.Id.ToString() + TEXT(" has an invalid movement."));
    }
    TArray<uint8> Visit;
    Visit.SetNumZeroed(Orders.Num());
    TFunction<void(int32)> Walk = [&](int32 I)
    {
        if (Visit[I] == 2) return;
        if (Visit[I] == 1) { Errors.Add(TEXT("Order prerequisites contain a cycle.")); return; }
        Visit[I] = 1;
        TSet<FName> Dependencies;
        for (FName Dependency : Orders[I].Prerequisites)
        {
            if (Dependencies.Contains(Dependency)) Errors.Add(TEXT("Duplicate order prerequisite."));
            Dependencies.Add(Dependency);
            const int32* Target = ById.Find(Dependency);
            if (!Target) Errors.Add(TEXT("Missing prerequisite: ") + Dependency.ToString());
            else Walk(*Target);
        }
        Visit[I] = 2;
    };
    for (int32 I = 0; I < Orders.Num(); ++I) Walk(I);
    return Errors.IsEmpty();
}
