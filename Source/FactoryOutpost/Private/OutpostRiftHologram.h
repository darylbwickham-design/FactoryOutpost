#pragma once

#include "CoreMinimal.h"
#include "Hologram/FGSpaceElevatorHologram.h"
#include "FGConstructDisqualifier.h"
#include "OutpostRiftHologram.generated.h"

class AFGBuildableTradingPost;

UCLASS()
class UFGCDOutpostCentreRequired : public UFGConstructDisqualifier
{
    GENERATED_BODY()
public:
    UFGCDOutpostCentreRequired()
    {
        mDisqfualifyingText=NSLOCTEXT("FactoryOutpost","RiftCentreRequired","Build the Rift at the centre of an Outpost.");
    }
};

// Use the native elevator placement, unique-building check and construction transaction.
// Only the Rift class uses this hologram.
UCLASS()
class AOutpostRiftHologram : public AFGSpaceElevatorHologram
{
    GENERATED_BODY()
public:
    AOutpostRiftHologram();
    virtual bool IsValidHitResult(const FHitResult& Hit) const override;
    virtual bool TrySnapToActor(const FHitResult& Hit) override;
    virtual void SetHologramLocationAndRotation(const FHitResult& Hit) override;
    virtual void GetIgnoredClearanceActors(TSet<AActor*>& Ignored) const override;
    virtual TArray<UFGFactoryConnectionComponent*> GetRelevantFactoryConnectionsForGuidelines() const override;
    virtual AActor* Construct(TArray<AActor*>& OutChildren, FNetConstructionID ConstructionID) override;
    void UpdateInletPreview(const class UOutpostProfile* Profile);

protected:
    virtual void CheckValidFloor() override;

private:
    AFGBuildableTradingPost* CentreHit(const FHitResult& Hit) const;
    bool SnapToCentre(const FHitResult& Hit);
};
