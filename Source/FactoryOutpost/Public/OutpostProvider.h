#pragma once
#include "CoreMinimal.h"
#include "OutpostProfile.h"
#include "FactoryWorldPlan.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutpostProvider.generated.h"

UENUM(BlueprintType)
enum class EOutpostControl : uint8 { Native, Provider, Disabled };

UENUM(BlueprintType)
enum class EOutpostField : uint8 { OrderAmount, Input, Pad, Feature, Tier, Movement, LinkedStorageRange, NativeAmount, ConstructionAmount };

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostChange
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite) EOutpostField Field=EOutpostField::OrderAmount;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Target;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TSoftClassPtr<class UFGItemDescriptor> Item;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Value=0;
};

UCLASS(BlueprintType)
class FACTORYOUTPOST_API UOutpostBalance : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Id;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Profile;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Revision=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FOutpostChange> Changes;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostGrant
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TSoftObjectPtr<UOutpostBalance> Patch;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<EOutpostField> Fields;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> Targets;
};

UCLASS(BlueprintType)
class FACTORYOUTPOST_API UOutpostProvider : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Plugin;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Selection;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 MinApi=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 MaxApi=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Revision=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) bool OfferSelection=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) bool CombinedSite=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) EOutpostControl HubControl=EOutpostControl::Native;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) EOutpostControl RiftControl=EOutpostControl::Native;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UOutpostProfile> Building;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UOutpostProfile> Progression;
    // Supply rows here for data-only providers. For an existing campaign
    // point Track at its already registered rows and leave Guide empty.
    UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Track;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FFactoryDefinition> Guide;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FFactoryCapabilityRequirement> Requirements;
    UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FOutpostGrant> Rebalance;
};

UCLASS()
class FACTORYOUTPOST_API UOutpostProviderLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable,Category="Factory Outpost|Providers",meta=(WorldContext="Context"))
    static bool RegisterOutpost(const UObject* Context,const UOutpostProvider* Definition,FString& Error);
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers",meta=(WorldContext="Context"))
    static EOutpostControl Control(const UObject* Context,bool Hub);
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers",meta=(WorldContext="Context"))
    static FString ActiveFingerprint(const UObject* Context);
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers",meta=(WorldContext="Context"))
    static TArray<FFactoryDefinition> ResolvedGuide(const UObject* Context);
    UFUNCTION(BlueprintPure,Category="Factory Outpost|Providers")
    static int32 MotionIndex(FName Movement);
    // True only means the request was routed. The server owns the result.
    UFUNCTION(BlueprintCallable,Category="Factory Outpost|Providers")
    static bool RequestOrder(class APlayerController* LocalPlayer,FName OrderId);
    static void Collect(UWorld& World);
    static const UOutpostProvider* Active(const UObject* Context);
};
