#pragma once

#include "Components/ActorComponent.h"
#include "OutpostPlan.h"
#include "OutpostMountHost.generated.h"

UCLASS(BlueprintType)
class FACTORYOUTPOST_API UOutpostMountHost : public UActorComponent
{
    GENERATED_BODY()

public:
    static void AttachToSite(AActor* Site);
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Mounts")
    FGuid GetOutpostSiteId() const;
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Mounts")
    TArray<FOutpostSeat> QueryOutpostSeats() const;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Mounts")
    bool TryHoldOutpostSeat(const FOutpostMountRequest& Request, FGuid& Hold, FText& Failure);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Mounts")
    bool CommitOutpostSeat(FGuid Hold, AActor* Equipment);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Mounts")
    void CancelOutpostHold(FGuid Hold);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Mounts")
    bool ReleaseOutpostSeat(FName Seat, AActor* Equipment);
};
