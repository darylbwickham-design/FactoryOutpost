#pragma once
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableHubTerminal.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "OutpostCampaignFoundation.generated.h"

struct FOutpostAnchor;
class UOutpostCampaignSite;
class UMaterialInstanceDynamic;

UCLASS(Abstract)
class FACTORYOUTPOST_API AOutpostCampaignFoundation : public AFGBuildable
{
    GENERATED_BODY()
public:
    AOutpostCampaignFoundation();
    UPROPERTY() TObjectPtr<UOutpostCampaignSite> SharedSite;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LandingMesh;
    UPROPERTY() TObjectPtr<USceneComponent> DeckFrame;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void PreSaveGame_Implementation(int32 SaveVersion,int32 GameVersion) override;
    virtual void ApplyCustomizationData_Native(const FFactoryCustomizationData& Data) override;
    static void ApplyEnamel(UMaterialInstanceDynamic* Paint,const FFactoryCustomizationData& Swatch);
    static const FOutpostAnchor* FindPad(const FVector& Local,double HalfSize,double Height);
    static const FOutpostAnchor* HitPad(const FHitResult& Hit,FTransform& Deck);
    static bool SnapWorkshop(AActor* Ghost,const FHitResult& Hit);
    static void IgnoreInstalledWorkshops(UWorld* World,TSubclassOf<AActor> Workshop,const FTransform& Deck,TSet<AActor*>& Ignored);
    static AOutpostCampaignFoundation* FindWorkshopPlatform(UWorld* World,const FVector& Position);
    static AOutpostCampaignFoundation* RecoverFoundation(UWorld* World,TSubclassOf<AOutpostCampaignFoundation> Class,const FTransform& Anchor);
    static void SetCampaignMarker(UWorld* World,const FVector& Location,bool Remove=false);
    static void UpdateCoveredHatchers(UWorld* World);
    static bool IsCoveredHatcher(const class AFGCrabHatcher* Hatcher);
    static int32 TargetTerminal(APlayerController* Player,const FTransform& SiteFrame,bool RiftAvailable);
    static bool OpenTerminal(APlayerController* Player,AFGBuildable* Terminal,bool Hub);
    static AFGBuildable* SpawnTerminal(UWorld* World,TSubclassOf<AFGBuildable> Class,const FTransform& SiteFrame,bool Hub,AActor* Owner);
    static void InstallBurners(AActor* SiteOwner,const FTransform& SiteFrame,AFGBuildable* Terminal,
        TArray<TObjectPtr<class AFGBuildableGeneratorFuel>>& Saved,int32 Count);
protected:
    void RetirePlatform();
private:
    void RefreshWildlife();
    FTimerHandle WildlifeTimer;
    bool RetiringPlatform=false;
};

UCLASS(Transient)
class FACTORYOUTPOST_API AOutpostCampaignHubTerminal : public AFGBuildableHubTerminal
{
    GENERATED_BODY()
public:
    virtual bool ShouldSave_Implementation() const override { return false; }
    virtual bool CanDismantle_Implementation() const override { return false; }
};

UCLASS(Transient)
class FACTORYOUTPOST_API AOutpostCampaignRiftTerminal : public AFGBuildableSpaceElevator
{
    GENERATED_BODY()
public:
    virtual bool ShouldSave_Implementation() const override { return false; }
    virtual bool CanDismantle_Implementation() const override { return false; }
    virtual bool AddAsRepresentation() override { return false; }
    virtual bool UpdateRepresentation() override { return false; }
};

UCLASS(Abstract)
class FACTORYOUTPOST_API AOutpostPortableReceiver : public AFGBuildable
{
    GENERATED_BODY()
public:
    AOutpostPortableReceiver();
};
