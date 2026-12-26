#include "OutpostPhysicalModels.h"
#include "OutpostProfile.h"
#include "OutpostLayoutLibrary.h"

TArray<FOutpostModelPart> OutpostModelParts(bool Hub, bool Docked, const UOutpostProfile* Profile)
{
    TArray<FOutpostModelPart> Parts;
    const auto Enabled = [&](EOutpostFeature Feature) { return !Profile || Profile->IsFeatureEnabled(Feature); };
    const auto Add = [&](FString Id, const TCHAR* Asset, FVector Position, double Yaw = 0., FVector Scale = FVector::OneVector)
    {
        FOutpostModelPart Part;
        Part.Id = FName(*Id); Part.Asset = FString::Printf(TEXT("/FactoryOutpost/Models/%s.%s"), Asset, Asset);
        Part.Local = FTransform(FRotator(0,Yaw,0),Position,Scale);
        Parts.Add(Part);
    };
    if (Hub)
    {
        // The existing terminal and walk-through remain on the deck.
        if (Enabled(EOutpostFeature::MilestoneShip))
            Add(TEXT("ship.pad"),TEXT("SM_V22Cradle"),FVector(2450.,4243.52448,680.),150.);
        if (Enabled(EOutpostFeature::Toilet))
            Add(TEXT("crew.privacy"),TEXT("SM_V22Privacy"),FVector(2125.,-865.,5.));
    }
    else
    {
        if (!Docked) Add(TEXT("rift.independent"),TEXT("SM_RiftIndependentBase"),FVector::ZeroVector);
        const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
        // SM_Input_01 uses +Y outward and a floor pivot. On the stock particle
        // accelerator that pivot is 100 cm forward and 100 cm below the connector.
        const FTransform InletToConnector(FRotator(0,-90,0), FVector(100,0,-100));
        for (const auto& Anchor : Anchors)
        {
            if (Profile && !Profile->IsInputEnabled(Anchor.Id)) continue;
            auto& Inlet = Parts.AddDefaulted_GetRef();
            Inlet.Id = Anchor.Id;
            Inlet.Asset = TEXT("/Game/FactoryGame/Buildable/Factory/FactoryInputs/Mesh/SM_Input_01.SM_Input_01");
            Inlet.Local = InletToConnector * Anchor.LocalTransform;
            // The cooked native frame spans X -4338..-4199 after yaw, and its
            // lowest vertices sit 55 cm above the connector's deck-relative pivot.
            auto& Recess = Parts.AddDefaulted_GetRef();
            Recess.Id = FName(*(Anchor.Id.ToString() + TEXT(".recess")));
            Recess.Asset = TEXT("/Game/FactoryGame/Buildable/-Shared/Material/InputFogPlane.InputFogPlane");
            Recess.Local = FTransform(FRotator(0., -90., 0.), FVector(-100., 0., 70.)) * Anchor.LocalTransform;
            Recess.VisualOnly = true;
        }
        for (int32 Bank = 0; Bank < 2; ++Bank)
        {
            bool Used = false;
            for (int32 I = Bank*3; I < Bank*3+3; ++I) Used |= !Profile || Profile->IsInputEnabled(Anchors[I].Id);
            if (!Used) continue;
            // Bank-specific shells leave the stairs and receiver balcony clear.
            // Partial banks use individual cassettes to avoid phantom openings.
            int32 Count=0;
            for(int32 I=Bank*3;I<Bank*3+3;++I)
                if(!Profile || Profile->IsInputEnabled(Anchors[I].Id))++Count;
            if(Count==3)
                Add(FString::Printf(TEXT("input.bank.%d"),Bank), Bank==0?TEXT("SM_V22Left"):TEXT("SM_V22Right"), FVector::ZeroVector);
            else
                for(int32 I=Bank*3; I<Bank*3+3; ++I)
                    if(!Profile || Profile->IsInputEnabled(Anchors[I].Id))
                        Add(Anchors[I].Id.ToString()+TEXT(".housing"),TEXT("SM_V22Single"),FVector(0.,Anchors[I].LocalTransform.GetLocation().Y,0.));
        }
    }
    return Parts;
}
