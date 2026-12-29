#pragma once
#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "OutpostProfile.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostPlan.h"
#include "OutpostSettlement.h"
#include "OutpostProviderRegistry.h"
#include "OutpostWorldState.generated.h"

class AFGBuildableTradingPost;
class AFGBuildableSpaceElevator;
class UFGGamePhase;
class AFGBuildableStorage;

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostProfileSelection
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, SaveGame) FName ProfileId = TEXT("factoryoutpost.vanilla");
    UPROPERTY(BlueprintReadOnly, SaveGame) FName ProviderId = TEXT("factoryoutpost");
    UPROPERTY(BlueprintReadOnly, SaveGame) int32 ApiVersion = 1;
    UPROPERTY(BlueprintReadOnly, SaveGame) int32 DefinitionVersion = 1;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FName> RequiredProviders;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostFeatureRule> Features;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostInputRule> Inputs;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostPadRule> Pads;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostConstructionBill> ConstructionBills;
    UPROPERTY(BlueprintReadOnly, SaveGame) float LinkedStorageRange = 3500.f;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostTierAssignment> Tiers;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostOrder> Orders;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostPhaseBill> NativeBills;
    void Capture(FName Provider, const UOutpostProfile& Profile);
    UOutpostProfile* Materialize(UObject* Outer) const;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostSocketOccupancy
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, SaveGame) FName SocketId;
    UPROPERTY(BlueprintReadOnly, SaveGame) FName ProviderId;
    UPROPERTY(BlueprintReadOnly, SaveGame) TObjectPtr<AActor> Occupant;
    UPROPERTY(BlueprintReadOnly, SaveGame) FOutpostActorBinding Identity;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostVisualState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, SaveGame) FOutpostSettlement Settlement;
    UPROPERTY(BlueprintReadOnly, SaveGame) int32 FromStage = 0;
    UPROPERTY(BlueprintReadOnly, SaveGame) int32 ToStage = 0;
    UPROPERTY(BlueprintReadOnly, SaveGame) int64 Serial = 0;
    UPROPERTY(BlueprintReadOnly) float StartServerSeconds = 0.f;
    UPROPERTY(SaveGame) float SavedElapsed = 0.f;
    UPROPERTY(SaveGame) bool PlayingRequestedMovement=false;
    UPROPERTY(SaveGame) TArray<int32> RequestedMovements;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostSiteState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, SaveGame) FGuid Id;
    UPROPERTY(BlueprintReadOnly, SaveGame) TObjectPtr<AFGBuildableTradingPost> Hub;
    UPROPERTY(BlueprintReadOnly, SaveGame) TObjectPtr<AFGBuildableSpaceElevator> Rift;
    UPROPERTY(BlueprintReadOnly, SaveGame) TObjectPtr<class AOutpostCampaignFoundation> Foundation;
    UPROPERTY(BlueprintReadOnly, SaveGame) TObjectPtr<AActor> LinkedStorage;
    UPROPERTY(SaveGame) FOutpostActorBinding HubIdentity;
    UPROPERTY(SaveGame) FOutpostActorBinding RiftIdentity;
    UPROPERTY(SaveGame) FOutpostActorBinding FoundationIdentity;
    UPROPERTY(SaveGame) FOutpostActorBinding StorageIdentity;
    UPROPERTY(BlueprintReadOnly, SaveGame) TArray<FOutpostSocketOccupancy> Sockets;
    UPROPERTY(BlueprintReadOnly, SaveGame) bool HubSite = false;
    UPROPERTY(BlueprintReadOnly, SaveGame) FOutpostVisualState Visual;
    bool bRiftLoaded = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOutpostNativePhaseCommitted, int64, Serial, UFGGamePhase*, Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOutpostWorldSettingsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOutpostTerminalUsed, AFGCharacterPlayer*, Player, AActor*, SiteOwner, bool, Hub);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOutpostOrderCommitted, FName, OrderId, FGuid, SiteId);

// Server-owned world options and stable site identities. Native actors retain all native balances.
UCLASS(BlueprintType)
class FACTORYOUTPOST_API AOutpostWorldState : public AModSubsystem, public IFGSaveInterface
{
    GENERATED_BODY()
public:
    AOutpostWorldState();
    UFUNCTION(NetMulticast, Reliable)
    void MulticastLandedGift(class AFGFallingGiftBundle* Gift, FVector Location);
    virtual void BeginPlay() override;
    bool SupportsWorldPlan() const;
    bool ValidateSavedSites(bool bAllowLegacy, FString& Error) const;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual bool ShouldSave_Implementation() const override { return true; }
    virtual bool NeedTransform_Implementation() override { return false; }
    virtual void GatherDependencies_Implementation(TArray<UObject*>& Out) override;
    virtual void PreSaveGame_Implementation(int32 SaveVersion, int32 GameVersion) override;

    UFUNCTION(BlueprintPure, Category="Factory Outpost", meta=(WorldContext="WorldContext"))
    static AOutpostWorldState* Get(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Providers")
    bool RegisterProvider(FName ProviderId, int32 ApiVersion, TArray<FString>& Errors);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Providers")
    bool RegisterProfile(FName ProviderId, const UOutpostProfile* Profile, TArray<FString>& Errors);
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Providers")
    TArray<FName> GetRegisteredProfiles() const;
    const UOutpostProfile* FindRegisteredProfile(FName Id) const;
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Settings")
    const UOutpostProfile* GetBuildingProfile() const;
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Settings")
    FOutpostProfileSelection GetBuildingSelection() const { return BuildingSelection; }
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Settings")
    FOutpostProfileSelection GetProgressionSelection() const { return ProgressionSelection; }
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Settings")
    bool ApplyBuildingProfile(FName ProfileId, TArray<FString>& Errors);
    bool SetLinkedStorageRange(float Centimetres, TArray<FString>& Errors, bool bPreview);
    static void BindSettings(TArray<FOutpostSetting>& Settings, TFunction<AOutpostWorldState*()> Resolve);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Progress")
    bool ApplyProgressionProfile(FName ProfileId, TArray<FString>& Errors);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Progress")
    bool ApplyCustomProgression(const TArray<FOutpostTierAssignment>& Tiers,
        const TArray<FOutpostOrder>& Orders, TArray<FString>& Errors);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Progress")
    bool ApplyProgressionDefinition(const FOutpostProfileSelection& Definition,TArray<FString>& Errors);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Progress")
    bool SubmitOrder(FName OrderId, class AFGCharacterPlayer* Player, TArray<FString>& Errors);
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Progress")
    TArray<FName> GetCompletedOrders() const { return CompletedOrders; }
    UPROPERTY(BlueprintAssignable) FOutpostTerminalUsed OnTerminalUsed;
    UPROPERTY(BlueprintAssignable) FOutpostOrderCommitted OnOrderCommitted;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Site")
    bool AdoptVanillaBuilding(class AFGBuildable* Building,bool Preview,TArray<FString>& Errors);

    UFUNCTION(BlueprintPure, Category="Factory Outpost|Site")
    TArray<FOutpostSiteState> GetSites() const { return Sites; }
    void ReconcileRift(class UOutpostCarrierComponent& Carrier);
    void BeginRiftDeployment(AFGBuildableSpaceElevator* Rift);
    const FOutpostVisualState* FindRiftVisual(const AFGBuildableSpaceElevator* Rift) const;
    UFUNCTION(BlueprintCallable, Category="Factory Outpost|Sockets")
    bool GetSockets(FGuid SiteId, TArray<FOutpostAnchor>& WorldAnchors) const;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Sockets")
    bool ReserveSocket(FGuid SiteId, FName SocketId, FName ProviderId, AActor* Occupant,
        FTransform& WorldTransform, TArray<FString>& Errors);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Sockets")
    bool ReleaseSocket(FGuid SiteId, FName SocketId, AActor* Occupant);
    FGuid MountSiteFor(const AActor* SiteActor) const;
    TArray<FOutpostSeat> QueryMountSeats(const AActor* SiteActor) const;
    bool HoldMountSeat(AActor* SiteActor, const FOutpostMountRequest& Request, FGuid& Token, FText& Failure);
    bool CommitMountSeat(AActor* SiteActor, FGuid Token, AActor* Equipment);
    void CancelMountSeat(const AActor* SiteActor, FGuid Token);
    void RetireMountSite(const AActor* SiteActor);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Delivery")
    bool SetLinkedStorage(FGuid SiteId, AFGBuildableStorage* Storage, TArray<FString>& Errors);

    // Raised on the authority only, after the native manager commits a different phase.
    // Reconnection and loading return state through getters and never replay this event.
    UPROPERTY(BlueprintAssignable) FOutpostNativePhaseCommitted OnNativePhaseCommitted;
    UPROPERTY(BlueprintAssignable) FOutpostWorldSettingsChanged OnSettingsChanged;
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Progress")
    int64 GetCommitSerial() const { return CommitSerial; }

protected:
    virtual void Init() override;
private:
    friend class UOutpostProviderRegistry;
    friend class UOutpostCarrierComponent;
    friend class UOutpostCampaignSite;
    // BeginPlay (including adoption and streaming) requests discovery on
    // the next normal refresh. Keep a slow reconciliation for missed signals.
    bool DiscoveryPending=true;
    double NextDiscovery=0.;
    bool DiscoveryDue();
    bool ActivateProvider(FString& Error);
    bool BindProvider(FString& Error);
    void RefuseBinding(const FString& Error);
    bool Started=false;
    bool BindingFailed=false;
    UPROPERTY(ReplicatedUsing=RulesReplicated, SaveGame) FOutpostProfileState ProviderState;
    UPROPERTY(ReplicatedUsing=RulesReplicated, SaveGame) FString ProfileFingerprint;
    UPROPERTY(ReplicatedUsing=RulesReplicated, SaveGame) FOutpostPlanStamp BoundPlan;
    void Refresh();
    int32 RiftTarget(int32 CustomStage,int32 FallbackStage) const;
    FOutpostSiteState& FindOrCreateCarrierSite(AFGBuildableTradingPost* Hub, AFGBuildableSpaceElevator* Rift);
    void ReconcileSiteActors(FOutpostSiteState& Site);
    void RefreshCombinedSites();
    bool SetProgression(FName ProviderId, const UOutpostProfile& Profile, TArray<FString>& Errors,
        bool bPreview = false, bool bNotify = true);
    void StoreProgressionSelection(const FOutpostProfileSelection& Selection);
    void RestoreSchematicTiers();
    bool ValidateNativeBills(const UOutpostProfile& Profile,TArray<FString>& Errors) const;
    void RestoreNativeBills();
    bool ValidateConstructionBills(const UOutpostProfile& Profile,TArray<FString>& Errors) const;
    bool SetBuildingRules(const UOutpostProfile* Profile, FName Owner, TArray<FString>& Errors,
        bool bPreview, bool bNotify = true);
    void StoreBuildingSelection(const FOutpostProfileSelection& Selection);
    void NotifySettingsCommitted();
    void UpdateConstructionBills();
    void RestoreConstructionBills();
    struct FRecipeCostSnapshot
    {
        TWeakObjectPtr<class UFGRecipe> Recipe;
        TArray<FItemAmount> Cost;
        TArray<FItemAmount> Written;
    };
    TArray<FRecipeCostSnapshot> OriginalConstructionBills;
    TMap<UClass*,int32> AppliedTiers;
    void UpdateNativeBills();
    void UpdateSchematicTiers();
    void CollectLinkedDelivery(FOutpostSiteState& Site);
    UFUNCTION() void NativePhaseChanged(UFGGamePhase* Phase, bool SuppressNarrative);
    UFUNCTION() void RulesReplicated();
    UFUNCTION() void RestoreAdoptedBuildings();
    UPROPERTY(SaveGame, Replicated) int32 SaveSchema = 1;
    UPROPERTY(SaveGame, ReplicatedUsing=RulesReplicated) FOutpostProfileSelection BuildingSelection;
    UPROPERTY(SaveGame, ReplicatedUsing=RulesReplicated) FOutpostProfileSelection ProgressionSelection;
    UPROPERTY(SaveGame, Replicated) TArray<FOutpostSiteState> Sites;
    UPROPERTY(SaveGame, ReplicatedUsing=RestoreAdoptedBuildings) TArray<TObjectPtr<class AFGBuildable>> AdoptedBuildings;
    UPROPERTY(SaveGame, Replicated) int64 CommitSerial = 0;
    UPROPERTY(SaveGame, Replicated) TArray<FName> CompletedOrders;
    UPROPERTY(SaveGame, Replicated) int32 CustomVisualStage = 0;
    UPROPERTY(SaveGame) TArray<int32> PendingRiftMovements;
    UPROPERTY(Transient) TMap<TObjectPtr<UClass>, int32> OriginalSchematicTiers;
    // Stored separately because nested arrays are unsupported by UHT maps.
    UPROPERTY(Transient) TArray<FOutpostPhaseBill> OriginalPhaseBills;
    UPROPERTY(Transient) TArray<FOutpostPhaseBill> WrittenPhaseBills;
    bool SubmittingOrder = false;
    UPROPERTY(SaveGame) TObjectPtr<UFGGamePhase> LastNativePhase;
    UPROPERTY(SaveGame) TArray<TObjectPtr<UFGGamePhase>> CommittedNativePhases;
    UPROPERTY(Transient) TObjectPtr<UOutpostProfile> EffectiveBuildingProfile;
    UPROPERTY(Transient) TMap<FName, TObjectPtr<UOutpostProfile>> Profiles;
    TMap<FName, FName> ProfileOwners;
    TMap<FName, int32> ProviderVersions;
    struct FSeatHold
    {
        FGuid Site;
        FName Seat;
        TWeakObjectPtr<AActor> Host;
        TWeakObjectPtr<AActor> Requester;
        TWeakObjectPtr<UClass> EquipmentClass;
        double Expires = 0.;
    };
    TMap<FGuid, FSeatHold> SeatHolds;
    FTimerHandle RefreshTimer;
    bool PhaseDelegateBound = false;
    bool ApplyingRules = false;
    bool PreparingProvider = false;
};
