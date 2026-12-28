#pragma once
// Example consumer only. Include from the FoundryLab world module, outside
// FactoryOutpost. Call in CONSTRUCTION on all roles before the common freeze.
#include "OutpostProvider.h"
#include "OutpostProviderRegistry.h"
#include "Module/GameWorldModule.h"
#include "Engine/World.h"
#include "OutpostProfile.h"
#include "Resources/FGItemDescriptor.h"

namespace FoundryLab
{
// API 1.1. Either register this normal-world replacement or leave the
// vanilla base active. No FactoryParts campaign owner or startup flag.
inline bool RegisterPrimary(UGameWorldModule* Source,FString& Error)
{
    auto* A=NewObject<UOutpostProfileAsset>(Source,NAME_None,RF_Transient);
    A->Plugin=TEXT("FoundryLab");
    A->ProviderId=TEXT("FoundryLab.Provider");
    A->ProfileId=TEXT("FoundryLab.Profile.Workshop");
    A->AllowedExtensions.Add(TEXT("FoundryLab.Profile.Service"));
    auto& Grant=A->Grants.AddDefaulted_GetRef();
    Grant.ProfileId=A->AllowedExtensions[0];
    Grant.Fields={EOutpostField::Input,EOutpostField::LinkedStorageRange};
    Grant.Targets={TEXT("factoryoutpost.input.06"),TEXT("FactoryOutpost.LinkedStorage")};
    A->Progression=NewObject<UOutpostProfile>(A);
    A->Progression->Id=TEXT("FoundryLab.Progression");
    auto& Job=A->Progression->Orders.AddDefaulted_GetRef();
    Job.Id=TEXT("FoundryLab.Plates");
    Job.Cost.Emplace(LoadClass<UFGItemDescriptor>(nullptr,
        TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C")),10);
    Job.Movements.Add(2);
A->Building = NewObject<UOutpostProfile>(A);
A->Building->Id = TEXT("FoundryLab.Hardware");
auto& Rule = A->Building->Features.AddDefaulted_GetRef();
Rule.Feature = EOutpostFeature::ConveyorInputs;
Rule.Override = EOutpostOverride::Disabled;
A->RiftControl = EOutpostControl::Disabled; Job.DeliverAtHub = true; A->HubControl = EOutpostControl::Provider;
    A->Track=TEXT("FoundryLab.Guide");
    auto& Entry=A->Guide.AddDefaulted_GetRef();
    Entry.Id=TEXT("FoundryLab.Profile.Workshop.Plates");
    Entry.Track=A->Track;
    Entry.bEntry=true;
    Entry.bEndsTrack=true;
    Entry.Shipment=EFactoryShipmentAction::Order;
    Entry.Order=Job.Id;
    Entry.Movement=TEXT("FactoryOutpost.Rift.Motion.2");
    auto* Registry=Source->GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
    return Registry && Registry->RegisterProfile(Source,A,Error);
}

// Place FoundryLab.Profile.Service.json under Content/Outpost/Profiles.
// With CustomBase=false, this extension can run completely independently.
inline bool RegisterService(UGameWorldModule* Source,bool CustomBase,FString& Error)
{
    auto* A=NewObject<UOutpostProfileAsset>(Source,NAME_None,RF_Transient);
    A->Plugin=TEXT("FoundryLab");
    A->ProviderId=TEXT("FoundryLab.Service");
    A->ProfileId=TEXT("FoundryLab.Profile.Service");
    A->Mode=EOutpostProfileMode::Extend;
    A->BaseProfileId=CustomBase?TEXT("FoundryLab.Profile.Workshop"):TEXT("FactoryOutpost.Profile.Vanilla");
    A->ReadSettingsPatch=true;
    auto* Registry=Source->GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
    return Registry && Registry->RegisterExtension(Source,A,Error);
}

// API 1.0 compatibility fixture. Run separately from the 1.1 examples.
inline bool RegisterWorkshop(UObject* WorldContext,FString& Error)
{
    auto* Manifest=NewObject<UOutpostProvider>(WorldContext,NAME_None,RF_Transient);
    Manifest->Plugin=TEXT("FoundryLab");
    Manifest->Selection=TEXT("FoundryLab.Workshop");
    Manifest->Building=NewObject<UOutpostProfile>(Manifest);
    Manifest->Building->Id=TEXT("FoundryLab.Hardware");
    auto& Input=Manifest->Building->Inputs.AddDefaulted_GetRef();
    Input.InputId=TEXT("factoryoutpost.input.06");
    Input.Override=EOutpostOverride::Disabled;
    auto& Pad=Manifest->Building->Pads.AddDefaulted_GetRef();
    Pad.PadId=TEXT("factoryoutpost.pad.03");
    Pad.Enabled=true;
    Manifest->Progression=NewObject<UOutpostProfile>(Manifest);
    Manifest->Progression->Id=TEXT("FoundryLab.Orders");
    auto& Order=Manifest->Progression->Orders.AddDefaulted_GetRef();
    Order.Id=TEXT("FoundryLab.Sample");
    Order.Cost.Emplace(LoadClass<UFGItemDescriptor>(nullptr,
        TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C")),10);
    Order.Movements.Add(2);
    Manifest->Track=TEXT("FoundryLab.Guide");
    auto& Step=Manifest->Guide.AddDefaulted_GetRef();
    Step.Id=TEXT("FoundryLab.Guide.Sample");
    Step.bEntry=true;
    Step.bEndsTrack=true;
    Step.Track=Manifest->Track;
    Step.Shipment=EFactoryShipmentAction::Order;
    Step.Order=Order.Id;
    Step.Movement=TEXT("FactoryOutpost.Rift.Motion.2");
    // SubmitOrder owns this payment. The guide references the order by ID.
    return UOutpostProviderLibrary::RegisterOutpost(WorldContext,Manifest,Error);
}
}

