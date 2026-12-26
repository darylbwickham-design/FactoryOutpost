#pragma once

#include "Components/ActorComponent.h"
#include "FactoryCapabilities.h"
#include "OutpostMountHost.generated.h"

UCLASS(BlueprintType)
class FACTORYOUTPOST_API UOutpostMountHost : public UActorComponent, public IFactoryMountHost
{
    GENERATED_BODY()

public:
    static void AttachToSite(AActor* Site);
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual FGuid GetFactorySiteId_Implementation() const override;
    virtual TArray<FFactorySeat> QueryFactorySeats_Implementation() const override;
    virtual bool TryHoldFactorySeat_Implementation(const FFactoryMountRequest& Request, FGuid& Hold,
                                                   FText& Failure) override;
    virtual bool CommitFactorySeat_Implementation(FGuid Hold, AActor* Equipment) override;
    virtual void CancelFactoryHold_Implementation(FGuid Hold) override;
    virtual bool ReleaseFactorySeat_Implementation(FName Seat, AActor* Equipment) override;
};
