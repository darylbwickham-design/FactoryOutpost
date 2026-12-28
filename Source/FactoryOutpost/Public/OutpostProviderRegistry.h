#pragma once

#include "OutpostProvider.h"
#include "Subsystems/WorldSubsystem.h"
#include "OutpostProviderRegistry.generated.h"

class UGameWorldModule;

UENUM(BlueprintType)
enum class EOutpostProfileMode : uint8 { Replace, Extend };

// A base owner may authorize edits to individual existing fields. Allowing an
// extension by ID alone permits it to add its own orders, not rewrite the base.
USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostExtensionGrant
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ProfileId;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<EOutpostField> Fields;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> Targets;
};

UCLASS(BlueprintType)
class FACTORYOUTPOST_API UOutpostProfileAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Plugin;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ProviderId;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ProfileId;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Schema=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 ApiMajor=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 MinApiMinor=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 ContentRevision=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) bool RequestActivation=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) bool ReadSettingsPatch=false;
    // None means a normal world. This never chooses a FactoryParts campaign.
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Campaign;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) EOutpostProfileMode Mode=EOutpostProfileMode::Replace;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName BaseProfileId;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 BaseRevision=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> AllowedExtensions;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FOutpostExtensionGrant> Grants;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FOutpostCapabilityRequirement> Requirements;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FOutpostChange> Settings;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FOutpostGrant> Rebalance;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) bool CombinedSite=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) EOutpostControl HubControl=EOutpostControl::Native;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) EOutpostControl RiftControl=EOutpostControl::Native;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UOutpostProfile> Building;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UOutpostProfile> Progression;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Track;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FOutpostDefinition> Guide;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostProfileState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly,SaveGame) FName Id;
    UPROPERTY(BlueprintReadOnly,SaveGame) FName ProviderId;
    UPROPERTY(BlueprintReadOnly,SaveGame) int32 Revision=0;
    UPROPERTY(BlueprintReadOnly,SaveGame) FString Fingerprint;
    UPROPERTY(BlueprintReadOnly,SaveGame) bool Vanilla=false;
    UPROPERTY(BlueprintReadOnly,SaveGame) TArray<FName> Extensions;
    bool Matches(const FOutpostProfileState& Other) const
    {
        return !Id.IsNone() && Id==Other.Id && ProviderId==Other.ProviderId && Revision==Other.Revision &&
            Fingerprint==Other.Fingerprint && Vanilla==Other.Vanilla && Extensions==Other.Extensions;
    }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOutpostProfileReady,FOutpostProfileState,Profile);

UCLASS(BlueprintType)
class FACTORYOUTPOST_API UOutpostProviderRegistry : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    static constexpr int32 ApiMajor=1;
    static constexpr int32 ApiMinor=1;
    UFUNCTION(BlueprintCallable,Category="Factory Outpost|Providers")
    bool RegisterProfile(UGameWorldModule* Source,UOutpostProfileAsset* Asset,FString& Error);
    UFUNCTION(BlueprintCallable,Category="Factory Outpost|Providers")
    bool RegisterExtension(UGameWorldModule* Source,UOutpostProfileAsset* Asset,FString& Error);
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers")
    bool Validate(const UOutpostProfileAsset* Asset,FString& Error) const;
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers")
    FOutpostProfileState GetEffectiveProfile() const { return bReady?State:FOutpostProfileState{}; }
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers")
    bool IsProfileReady() const { return bReady; }
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers")
    TArray<FString> GetDiagnostics() const { return Errors; }
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers")
    TArray<FOutpostOrder> GetOrders() const;
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers")
    TArray<FOutpostDefinition> GetGuide() const;
    UPROPERTY(BlueprintAssignable,Category="Factory Outpost|Providers") FOutpostProfileReady OnProfileReady;
    void Collect(FString& Error);
    virtual void Deinitialize() override;
private:
    friend class AOutpostWorldState;
    friend class UOutpostCampaignSite;
    friend class UOutpostProviderLibrary;
    friend class FOutpostRegistryTest;
    bool Queue(FName Owner,UOutpostProfileAsset* Asset,EOutpostProfileMode Expected,FString& Error);
    bool EnsureResolver(FString& Error);
    bool Reject(const FString& Reason,FString& Error);
    bool Prepare(const FOutpostResolvedPlan& Plan,FString& Error);
    bool Arm(UOutpostProvider* Definition,const FOutpostProfileState& Profile,FString& Error);
    bool ArmLegacy(UOutpostProvider* Definition,const FString& Hash,FString& Error);
    bool StageClaim(FName Plugin,UOutpostProfile* Building,const FOutpostResolvedPlan& Plan,FString& Error);
    bool Bind(class AOutpostWorldState& WorldState,const FOutpostProfileState& Saved,FString& Error);
    void Publish();
    void Undo();
    UPROPERTY(Transient) TArray<TObjectPtr<UOutpostProfileAsset>> Requests;
    UPROPERTY(Transient) TArray<TObjectPtr<UOutpostProfileAsset>> Sources;
    UPROPERTY(Transient) TObjectPtr<UOutpostProvider> Pending;
    UPROPERTY(Transient) TArray<FOutpostDefinition> Guide;
    FOutpostProfileState State;
    TArray<FString> Errors;
    FName Required;
    bool bResolver=false;
    bool bClosed=false;
    bool bArmed=false;
    bool bBound=false;
    bool bReady=false;
    bool bClaim=false;
};
