#include "OutpostSettingsProfiles.h"

#include "FactorySettings.h"
#include "JsonObjectConverter.h"
#include "OutpostWorldState.h"

namespace
{
using FResolveOutpost = TFunction<AOutpostWorldState*()>;

template<class T>
FString Encode(const T& Value)
{
    FString Json;
    FJsonObjectConverter::UStructToJsonObjectString(Value, Json, 0, 0, 0, nullptr, false);
    return Json;
}

template<class T>
bool Decode(const FString& Json, T& Value, FString& Error)
{
    FText Reason;
    if (FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Value, 0, 0, true, &Reason))
        return true;
    Error = Reason.IsEmpty() ? FString(TEXT("Invalid Outpost rules JSON.")) : Reason.ToString();
    return false;
}

template<class T>
FFactorySetting Structured(FName Id, const TCHAR* Section, const TCHAR* Label, const TCHAR* Help)
{
    FFactorySetting Field;
    Field.Id = Id;
    Field.Section = Section;
    Field.Label = Label;
    Field.Help = Help;
    Field.Type = EFactorySettingType::Structured;
    Field.Default = Encode(T{});
    Field.Normalize = [](FString& Json, FString& Error)
    {
        T Value;
        if (!Decode(Json, Value, Error)) return false;
        Json = Encode(Value);
        return !Json.IsEmpty();
    };
    return Field;
}

bool Report(bool bSuccess, const TArray<FString>& Errors, FString& Error)
{
    if (!bSuccess)
        Error = Errors.IsEmpty() ? FString(TEXT("The Outpost world state is unavailable.")) : FString::Join(Errors, TEXT("\n"));
    return bSuccess;
}
}

void AOutpostWorldState::BindSettings(UFactorySettings& Settings, FResolveOutpost Resolve)
{
    auto Notify = [Resolve]
    {
        if (auto* State = Resolve()) State->NotifySettingsCommitted();
    };
    auto SaveBuilding = [Resolve]() -> TFunction<void()>
    {
        auto* State = Resolve();
        if (!State) return {};
        return [State = TWeakObjectPtr<AOutpostWorldState>(State), Prior = State->BuildingSelection]
        {
            if (auto* WorldState = State.Get()) WorldState->StoreBuildingSelection(Prior);
        };
    };

    FFactorySetting Range;
    Range.Id = TEXT("FactoryOutpost.Buildings.StorageRange");
    Range.Section = TEXT("Outpost buildings");
    Range.Label = TEXT("Linked storage range");
    Range.Help = TEXT("Distance in metres from a Rift intake. Unlink affected containers before reducing the range.");
    Range.Default = TEXT("35.0");
    Range.Type = EFactorySettingType::Number;
    Range.Minimum = 1.0;
    Range.Maximum = 1000.0;
    Range.Read = [Resolve]
    {
        const auto* State = Resolve();
        return FString::SanitizeFloat(State ? State->BuildingSelection.LinkedStorageRange / 100.f : 35.f);
    };
    const auto SetRange = [Resolve](const FString& Value, FString& Error, bool bPreview)
    {
        TArray<FString> Errors;
        auto* State = Resolve();
        if (!State) return Report(false, Errors, Error);
        auto* Draft = State->BuildingSelection.Materialize(State);
        Draft->LinkedStorageRange = FCString::Atof(*Value) * 100.f;
        return Report(State->SetBuildingRules(Draft, State->BuildingSelection.ProviderId, Errors, bPreview, false), Errors, Error);
    };
    Range.Validate = [SetRange](const FString& Value, FString& Error) { return SetRange(Value, Error, true); };
    Range.Write = [SetRange](const FString& Value, FString& Error) { return SetRange(Value, Error, false); };
    Range.CaptureUndo = SaveBuilding;
    Range.NotifyCommitted = Notify;
    Settings.Add(MoveTemp(Range));

    auto Building = Structured<FOutpostBuildingSettings>(TEXT("FactoryOutpost.Buildings.Rules"),
        TEXT("Outpost buildings"), TEXT("Facilities, inlets, pads and construction bills"),
        TEXT("Edit the JSON arrays in this profile. Empty arrays restore inherited rules. Connected inlets and occupied pads are protected."));
    Building.Read = [Resolve]
    {
        FOutpostBuildingSettings Rules;
        if (const auto* State = Resolve())
        {
            const auto& Saved = State->BuildingSelection;
            Rules.Features = Saved.Features;
            Rules.Inputs = Saved.Inputs;
            Rules.Pads = Saved.Pads;
            Rules.ConstructionBills = Saved.ConstructionBills;
        }
        return Encode(Rules);
    };
    const auto SetBuilding = [Resolve](const FString& Value, FString& Error, bool bPreview)
    {
        auto* State = Resolve();
        TArray<FString> Errors;
        if (!State) return Report(false, Errors, Error);
        FOutpostBuildingSettings Rules;
        if (!Decode(Value, Rules, Error)) return false;
        auto* Draft = State->BuildingSelection.Materialize(State);
        Draft->Features = MoveTemp(Rules.Features);
        Draft->Inputs = MoveTemp(Rules.Inputs);
        Draft->Pads = MoveTemp(Rules.Pads);
        Draft->ConstructionBills = MoveTemp(Rules.ConstructionBills);
        return Report(State->SetBuildingRules(Draft, State->BuildingSelection.ProviderId, Errors, bPreview, false), Errors, Error);
    };
    Building.Validate = [SetBuilding](const FString& Value, FString& Error) { return SetBuilding(Value, Error, true); };
    Building.Write = [SetBuilding](const FString& Value, FString& Error) { return SetBuilding(Value, Error, false); };
    Building.CaptureUndo = SaveBuilding;
    Building.NotifyCommitted = Notify;
    Settings.Add(MoveTemp(Building));

    auto Progress = Structured<FOutpostProgressionSettings>(TEXT("FactoryOutpost.Progression.Rules"),
        TEXT("Outpost progression"), TEXT("Milestone tiers, custom orders and native phase bills"),
        TEXT("Edit the JSON arrays in this profile. Preview checks prerequisites, payment in progress and completed orders."));
    Progress.Read = [Resolve]
    {
        FOutpostProgressionSettings Rules;
        if (const auto* State = Resolve())
        {
            const auto& Saved = State->ProgressionSelection;
            Rules.Tiers = Saved.Tiers;
            Rules.Orders = Saved.Orders;
            Rules.NativeBills = Saved.NativeBills;
        }
        return Encode(Rules);
    };
    const auto SetProgress = [Resolve](const FString& Value, FString& Error, bool bPreview)
    {
        auto* State = Resolve();
        TArray<FString> Errors;
        if (!State) return Report(false, Errors, Error);
        FOutpostProgressionSettings Rules;
        if (!Decode(Value, Rules, Error)) return false;
        auto* Draft = State->ProgressionSelection.Materialize(State);
        Draft->Tiers = MoveTemp(Rules.Tiers);
        Draft->Orders = MoveTemp(Rules.Orders);
        Draft->NativeBills = MoveTemp(Rules.NativeBills);
        return Report(State->SetProgression(State->ProgressionSelection.ProviderId, *Draft, Errors, bPreview, false), Errors, Error);
    };
    Progress.Validate = [SetProgress](const FString& Value, FString& Error) { return SetProgress(Value, Error, true); };
    Progress.Write = [SetProgress](const FString& Value, FString& Error) { return SetProgress(Value, Error, false); };
    Progress.CaptureUndo = [Resolve]() -> TFunction<void()>
    {
        auto* State = Resolve();
        if (!State) return {};
        return [State = TWeakObjectPtr<AOutpostWorldState>(State), Prior = State->ProgressionSelection]
        {
            if (auto* WorldState = State.Get()) WorldState->StoreProgressionSelection(Prior);
        };
    };
    Progress.NotifyCommitted = Notify;
    Settings.Add(MoveTemp(Progress));
}
