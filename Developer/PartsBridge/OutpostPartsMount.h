#pragma once

// Copy into the Private folder of the one consumer module that already
// depends on both mods. This is intentionally outside Outpost's UBT module.
#include "OutpostMountHost.h"
#include "FactoryCapabilities.h"
#include "OutpostPartsMount.generated.h"

UCLASS()
class UOutpostPartsMount final : public UOutpostMountHost, public IFactoryMountHost
{
    GENERATED_BODY()
public:
    virtual FGuid GetFactorySiteId_Implementation() const override { return GetOutpostSiteId(); }

    virtual TArray<FFactorySeat> QueryFactorySeats_Implementation() const override
    {
        TArray<FFactorySeat> Result;
        for (const auto& Src:QueryOutpostSeats())
        {
            auto& Dst=Result.AddDefaulted_GetRef();
            Dst.Id=Src.Id;
            Dst.WorldFrame=Src.WorldFrame;
            Dst.LocalClearance=Src.LocalClearance;
            Dst.AcceptedTags=Src.AcceptedTags;
            Dst.Occupant=Src.Occupant;
            Dst.bReserved=Src.bReserved;
        }
        return Result;
    }

    virtual bool TryHoldFactorySeat_Implementation(const FFactoryMountRequest& Src,FGuid& Hold,FText& Failure) override
    {
        FOutpostMountRequest Dst;
        Dst.Seat=Src.Seat;
        Dst.EquipmentClass=Src.EquipmentClass;
        Dst.RequiredClearance=Src.RequiredClearance;
        Dst.Tags=Src.Tags;
        Dst.Requester=Src.Requester;
        return TryHoldOutpostSeat(Dst,Hold,Failure);
    }

    virtual bool CommitFactorySeat_Implementation(FGuid Hold,AActor* Equipment) override
    { return CommitOutpostSeat(Hold,Equipment); }
    virtual void CancelFactoryHold_Implementation(FGuid Hold) override { CancelOutpostHold(Hold); }
    virtual bool ReleaseFactorySeat_Implementation(FName Seat,AActor* Equipment) override
    { return ReleaseOutpostSeat(Seat,Equipment); }
};
