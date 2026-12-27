#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OutpostSettlement.h"
#include "OutpostCampaignSite.generated.h"

USTRUCT()
struct FOutpostRequestedClip
{
    GENERATED_BODY()
    UPROPERTY() int32 Motion=0;
    UPROPERTY() float Start=-BIG_NUMBER;
};

// A combined site for providers that own their own build recipe and progression.
UCLASS(BlueprintType, ClassGroup=(Factory), meta=(BlueprintSpawnableComponent))
class FACTORYOUTPOST_API UOutpostCampaignSite : public UActorComponent
{
    GENERATED_BODY()
public:
    UOutpostCampaignSite();
    using FBuildingProfileFactory=class UOutpostProfile* (*)(UObject*);
    static bool ClaimBuildingRecipes(const UObject* Context,FName Provider,FBuildingProfileFactory MakeBuildingProfile);
    static void ReleaseBuildingRecipes(const UObject* Context,FName Provider);
    static bool HasRecipeProvider(const UObject* Context) { return !GetRecipeProvider(Context).IsNone(); }
    static FName GetRecipeProvider(const UObject* Context);
    static class UOutpostProfile* MakeCampaignBuildingProfile(UObject* Outer);
    static const TCHAR* DeckAsset();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost")
    void SetInstallationStage(int32 NewStage, float StartSeconds = -1.f);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost")
    void PulseRift(float StartSeconds);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost")
    bool PlayMotionClip(int32 Motion, float Elapsed = 0.f);
    bool HasMotionClip() const;
    float MotionClipElapsed() const;
    static float StageDuration(int32 Stage);
    void CaptureAnimationForSave();
    UFUNCTION(BlueprintCallable, Category="Factory Outpost")
    void Pack();
    UFUNCTION(BlueprintPure,Category="Factory Outpost")
    FOutpostSettlement GetSettlement() const { return Settlement; }
    UFUNCTION(BlueprintPure,Category="Factory Outpost")
    int32 GetInstallationStage() const { return Stage; }
    bool IsRetired() const { return Retired; }
    void PreviewMotion(int32 Step, float Fraction);
    void ResumeAnimation();
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Paint;
    class UMaterialInstanceDynamic* RigPaint() const;
private:
    UFUNCTION() void RefreshStage();
    UPROPERTY(ReplicatedUsing=RefreshStage,SaveGame) FOutpostSettlement Settlement;
    TSharedPtr<struct FOutpostShell> Shell;
    FTimerHandle SettlementTimer;
    UPROPERTY(ReplicatedUsing=RefreshStage, SaveGame) int32 Stage=0;
    UPROPERTY(ReplicatedUsing=RefreshStage, SaveGame) int32 PreviousStage=0;
    UPROPERTY(ReplicatedUsing=RefreshStage, Transient) float MotionStart=-BIG_NUMBER;
    UPROPERTY(ReplicatedUsing=RefreshStage, Transient) float PulseStart=-BIG_NUMBER;
    UPROPERTY(SaveGame) float SavedMotionElapsed=-1.f;
    UPROPERTY(SaveGame) float SavedPulseElapsed=-1.f;
    UPROPERTY(ReplicatedUsing=RefreshStage, Transient) FOutpostRequestedClip RequestedClip;
    UPROPERTY(SaveGame) int32 SavedClip=0;
    UPROPERTY(SaveGame) float SavedClipElapsed=0.f;
    UPROPERTY(Transient) TObjectPtr<class AOutpostDisplay> Display;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    bool Retired=false;
};
