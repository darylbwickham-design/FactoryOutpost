#pragma once

#include "OutpostPartsMount.h"
#include "FactoryWorldPlan.h"
#include "FactorySettings.h"
#include "Engine/World.h"

// No independent activation, per-world ledger or grants. All decisions
// come from the consumer's existing shared coordinator.
class FOutpostPartsAdapter final : public IOutpostPlanBridge
{
    static UFactoryWorldPlan* Plan(UWorld* World) { return World->GetSubsystem<UFactoryWorldPlan>(); }

public:
    template<typename T,typename S>
    static T Row(const S& Src)
    {
        T Dst;
        Dst.Id=Src.Id;
        Dst.Handler=Src.Handler;
        Dst.HandlerVersion=Src.HandlerVersion;
        Dst.StructuralRevision=Src.StructuralRevision;
        Dst.Requires=Src.Requires;
        for (const auto& Route:Src.Routes) Dst.Routes.AddDefaulted_GetRef().Requires=Route.Requires;
        Dst.bEntry=Src.bEntry;
        Dst.bRequired=Src.bRequired;
        Dst.Layout=Src.Layout;
        Dst.RequiredPorts=Src.RequiredPorts;
        Dst.PhysicalPorts=Src.PhysicalPorts;
        Dst.Bounds=Src.Bounds;
        Dst.Target=Src.Target;
        Dst.Field=Src.Field;
        Dst.Track=Src.Track;
        Dst.Before=Src.Before;
        Dst.After=Src.After;
        Dst.bEndsTrack=Src.bEndsTrack;
        Dst.Shipment=static_cast<decltype(Dst.Shipment)>(Src.Shipment);
        Dst.NativePhase=Src.NativePhase;
        Dst.Order=Src.Order;
        Dst.Movement=Src.Movement;
        Dst.Schematic=Src.Schematic;
        Dst.TrialPhaseClass=Src.TrialPhaseClass;
        Dst.TrialAfterNative=Src.TrialAfterNative;
        Dst.TrialPriorityOffset=Src.TrialPriorityOffset;
        for (const auto& Cost:Src.ShipmentCost)
        {
            auto& Item=Dst.ShipmentCost.AddDefaulted_GetRef();
            Item.Item=Cost.Item;
            Item.Amount=Cost.Amount;
        }
        Dst.Title=Src.Title;
        return Dst;
    }

    FName Selection() const override { return UFactoryWorldPlan::StartupSelection(); }
    UClass* MountClass() const override { return UOutpostPartsMount::StaticClass(); }

    bool Offer(UWorld* World,const FOutpostPlanOffer& Src,FString& Error) override
    {
        FFactoryProvider Dst;
        Dst.Pack.Id=Src.Pack.Id;
        Dst.Pack.Plugin=Src.Pack.Plugin;
        Dst.Pack.AssetRoot=Src.Pack.AssetRoot;
        Dst.Pack.SchemaVersion=Src.Pack.SchemaVersion;
        Dst.Pack.ContentRevision=Src.Pack.ContentRevision;
        Dst.Pack.Contract.Id=TEXT("FactoryParts.WorldPlan");
        Dst.Pack.Contract.MinVersion=Src.Pack.Contract.MinVersion;
        Dst.Pack.Contract.MaxVersion=Src.Pack.Contract.MaxVersion;
        for (const auto& Need:Src.Pack.Requirements)
        {
            auto& Req=Dst.Pack.Requirements.AddDefaulted_GetRef();
            Req.Id=Need.Id;
            Req.MinVersion=Need.MinVersion;
            Req.MaxVersion=Need.MaxVersion;
        }
        Dst.Campaign=Src.Campaign;
        Dst.ExtendsCampaign=Src.ExtendsCampaign;
        Dst.Capabilities=Src.Capabilities;
        for (const auto& Def:Src.Definitions) Dst.Definitions.Add(Row<FFactoryDefinition>(Def));
        return Plan(World) && Plan(World)->RegisterProvider(Dst,Error);
    }

    bool Handler(UWorld* World,FOutpostHandler Src,FString& Error) override
    {
        FFactoryHandler Dst;
        Dst.Owner=Src.Owner;
        Dst.Id=Src.Id;
        Dst.Version=Src.Version;
        if (Src.Prepare) Dst.Prepare=[Fn=MoveTemp(Src.Prepare)](const auto& Def,FString& Why)
        { return Fn(Row<FOutpostDefinition>(Def),Why); };
        if (Src.Apply) Dst.Apply=[Fn=MoveTemp(Src.Apply)](const auto& Def,FString& Why)
        { return Fn(Row<FOutpostDefinition>(Def),Why); };
        if (Src.Undo) Dst.Undo=[Fn=MoveTemp(Src.Undo)](const auto& Def)
        { Fn(Row<FOutpostDefinition>(Def)); };
        return Plan(World) && Plan(World)->RegisterHandler(MoveTemp(Dst),Error);
    }

    bool Finish(UWorld* World,FString& Error) override
    {
        auto* P=Plan(World);
        return P && P->Freeze(Selection(),Error) && P->Apply(nullptr,Error);
    }
    bool Read(UWorld* World,FOutpostResolvedPlan* View) const override
    {
        const auto* P=Plan(World);
        const auto* Frozen=P?P->GetPlan():nullptr;
        if (!Frozen) return false;
        if (View)
        {
            View->Stamp.Schema=Frozen->Stamp.Schema;
            View->Stamp.Structure=Frozen->Stamp.Structure;
            View->Stamp.Campaign=Frozen->Stamp.Campaign;
            View->Providers=Frozen->Providers;
            View->Reachable=Frozen->Reachable;
            for (const auto& Def:Frozen->Definitions) View->Definitions.Add(Row<FOutpostDefinition>(Def));
        }
        return true;
    }
    bool Applied(UWorld* World) const override { return Plan(World) && Plan(World)->HasApplied(); }
    bool Knows(UWorld* World,FName Id) const override { return Plan(World) && Plan(World)->KnowsCampaign(Id); }
    void Reject(UWorld* World,const FString& Reason) override
    { if (auto* P=Plan(World)) P->RejectAppliedWorld(Reason); }
    void Committed(UWorld* World,const FOutpostCommittedEvent& Src) override
    {
        FFactoryCommittedEvent Dst;
        Dst.Id=Src.Id;
        Dst.Source=Src.Source;
        Dst.Transaction=Src.Transaction;
        Dst.SchemaVersion=Src.SchemaVersion;
        if (auto* P=Plan(World)) P->PublishCommitted(Dst);
    }

    void Transport(UGameInstance* Instance) override { UFactorySettings::RegisterTransport(Instance); }
    void Open(APlayerController* Player) override { UFactorySettings::Open(Player,{}); }
    void Settings(UWorld* World,TArray<FOutpostSetting> Fields) override
    {
        auto* Registry=World->GetSubsystem<UFactorySettings>();
        if (!Registry) return;
        Registry->AddStartupSelection();
        for (auto& Src:Fields)
        {
            FFactorySetting Dst;
            Dst.Id=Src.Id;
            Dst.Section=Src.Section;
            Dst.Label=Src.Label;
            Dst.Help=Src.Help;
            Dst.Default=Src.Default;
            Dst.Type=Src.Type==EOutpostSettingType::Number?EFactorySettingType::Number:EFactorySettingType::Structured;
            Dst.Minimum=Src.Minimum;
            Dst.Maximum=Src.Maximum;
            Dst.Read=MoveTemp(Src.Read);
            Dst.Normalize=MoveTemp(Src.Normalize);
            Dst.Validate=MoveTemp(Src.Validate);
            Dst.Write=MoveTemp(Src.Write);
            Dst.CaptureUndo=MoveTemp(Src.CaptureUndo);
            Dst.NotifyCommitted=MoveTemp(Src.NotifyCommitted);
            Registry->Add(MoveTemp(Dst));
        }
    }
};
