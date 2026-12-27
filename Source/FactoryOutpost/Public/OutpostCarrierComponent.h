#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OutpostProfile.h"
#include "OutpostCarrierComponent.generated.h"

class AOutpostDisplay;
class UStaticMeshComponent;

// Added only to Factory Outpost's derived building assets. Never converts stock actors implicitly.
UCLASS(ClassGroup=(FactoryOutpost), BlueprintType, meta=(BlueprintSpawnableComponent))
class FACTORYOUTPOST_API UOutpostCarrierComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UOutpostCarrierComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UFUNCTION(BlueprintPure, Category="Factory Outpost|Site")
    FTransform GetDeckFrame() const;
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Site")
    bool IsModelReady() const { return ModelReady; }
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Site")
    int32 GetPhysicalPartCount() const { return PhysicalParts.Num() + ModelParts.Num(); }
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Settings")
    bool IsFeatureEnabled(EOutpostFeature Feature) const;
    bool IsLinkedDeliveryInProgress() const { return LinkedDeliveryInProgress; }
    bool CanApplyProfile(const UOutpostProfile* Profile, TArray<FString>& Errors) const;
    void RefreshFromSettings();
    void BeginDismantle();
    bool PreviewPhase(const struct FKey& Key);
    bool WasDismantled() const { return Removing && !Unloading; }
    bool IsBeingRemoved() const { return Removing; }
    static bool IsAlignedWithHub(const AActor* Actor, const class AFGBuildableTradingPost* Hub);
    static void IncludeDockedRift(const AFGBuildableTradingPost* Hub, TArray<AActor*>& Children);

private:
    friend class AOutpostWorldState;
    TSharedPtr<struct FOutpostShell> Shell;
    FTimerHandle SettlementTimer;
    void RefreshBody();
    void Refresh();
    void ReleaseRiftDisplay();
    bool BuildPhysicalDeck();
    void FitHubServices();
    void FitElevatorInputs();
    void ApplyProfilePresentation();
    bool RefreshAttachments();
    bool IsDocked() const;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PhysicalParts;
    UPROPERTY(Transient) TObjectPtr<AOutpostDisplay> Display;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> DeckPaint;
    TArray<float> AppliedSwatch;
    int32 AppliedColorSlot=INDEX_NONE;
    UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMeshComponent>> ModelParts;
    FTimerHandle RefreshTimer;
    TSet<TWeakObjectPtr<AActor>> FittedServices;
    bool ModelReady = false;
    bool PresentationDirty=true;
    bool LastDocked=false;
    bool LastComplete=false;
    TOptional<ECollisionEnabled::Type> SavedShipCollision;
    double NextDecorCheck=0.;
    bool Removing = false;
    bool Unloading = false;
    bool InputsFitted = false;
    bool SuppressedMarker = false;
    int32 VisualStage = INDEX_NONE;
    int32 PreviewStage = INDEX_NONE;
    bool LinkedDeliveryInProgress = false;
};
