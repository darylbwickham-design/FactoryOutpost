#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ItemAmount.h"
#include "OutpostProfile.generated.h"

// Inherit preserves native unlock and seasonal conditions. Enabled never grants an unlock.
UENUM(BlueprintType)
enum class EOutpostOverride : uint8 { Inherit, Enabled, Disabled };

UENUM(BlueprintType)
enum class EOutpostFeature : uint8
{
    CraftBench, Storage, Locker, Toilet, Calendar, MiniGame, MilestoneShip,
    BiomassPower, Respawn, ManualDelivery, ConveyorInputs, LinkedStorage, PackDockedRift,
    RiftCentreSnap, RiftIndependentPlacement, WorkshopPads, SharedDockMarker
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostFeatureRule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) EOutpostFeature Feature = EOutpostFeature::CraftBench;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) EOutpostOverride Override = EOutpostOverride::Inherit;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostInputRule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FName InputId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) EOutpostOverride Override = EOutpostOverride::Inherit;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostPadRule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FName PadId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) bool Enabled=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TSoftClassPtr<AActor> OccupantClass;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostTierAssignment
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TSoftClassPtr<class UFGSchematic> Schematic;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) int32 Tier = 0;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostOrder
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) bool DeliverAtHub = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<FName> Prerequisites;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<FItemAmount> Cost;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<TSoftClassPtr<class UFGSchematic>> Unlocks;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<TSoftClassPtr<class UFGRecipe>> RecipeUnlocks;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<TSoftClassPtr<class UFGSchematic>> RequiredSchematics;
    // An optional minimum native phase required before delivery.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TSoftObjectPtr<class UFGGamePhase> NativePhase;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<int32> Movements;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostPhaseBill
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TSoftObjectPtr<class UFGGamePhase> Phase;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<FItemAmount> Cost;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostConstructionBill
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) bool Hub=false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) TArray<FItemAmount> Cost;
};

UCLASS(BlueprintType)
class FACTORYOUTPOST_API UOutpostProfile : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id = TEXT("factoryoutpost.vanilla");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 ApiVersion = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 DefinitionVersion = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> RequiredProviders;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FOutpostFeatureRule> Features;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FOutpostInputRule> Inputs;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FOutpostPadRule> Pads;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FOutpostConstructionBill> ConstructionBills;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Units="cm")) float LinkedStorageRange = 3500.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FOutpostTierAssignment> Tiers;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FOutpostOrder> Orders;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FOutpostPhaseBill> NativeBills;

    UFUNCTION(BlueprintPure, Category="Factory Outpost")
    bool IsFeatureEnabled(EOutpostFeature Feature) const;
    UFUNCTION(BlueprintPure, Category="Factory Outpost")
    bool IsInputEnabled(FName InputId) const;
    UFUNCTION(BlueprintPure, Category="Factory Outpost")
    bool IsPadEnabled(FName PadId) const;
    bool AcceptsPadOccupant(FName PadId,const AActor* Occupant) const;
    UFUNCTION(BlueprintCallable, Category="Factory Outpost")
    bool Validate(TArray<FString>& Errors) const;
    bool ValidatePolicy(TArray<FString>& Errors,bool RequireNativeDelivery) const;
};
