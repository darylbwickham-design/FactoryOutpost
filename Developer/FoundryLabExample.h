#pragma once
// Example consumer only. Include from the FoundryLab world module, outside
// FactoryOutpost. Call in CONSTRUCTION on all roles before the common freeze.
#include "OutpostProvider.h"
#include "OutpostProfile.h"
#include "Resources/FGItemDescriptor.h"

namespace FoundryLab
{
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
