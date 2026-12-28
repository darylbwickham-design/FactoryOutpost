#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "Serialization/StructuredArchive.h"
#include "OutpostPlan.generated.h"

// Outpost owns the reflected data so even loading the plugin or reading a
// save never imports an optional mod's script package.
USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostCapabilityRequirement
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FName Id;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    int32 MinVersion = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    int32 MaxVersion = 1;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostPack
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FName Id;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FName Plugin;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FString AssetRoot;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    int32 SchemaVersion = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    int32 ContentRevision = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FOutpostCapabilityRequirement Contract;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TArray<FOutpostCapabilityRequirement> Requirements;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostSeat
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    FName Id;

    UPROPERTY(BlueprintReadOnly)
    FTransform WorldFrame = FTransform::Identity;

    UPROPERTY(BlueprintReadOnly)
    FBox LocalClearance = FBox(ForceInit);

    UPROPERTY(BlueprintReadOnly)
    TArray<FName> AcceptedTags;

    UPROPERTY(BlueprintReadOnly)
    TObjectPtr<AActor> Occupant;

    UPROPERTY(BlueprintReadOnly)
    bool bReserved = false;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostMountRequest
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FName Seat;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TSubclassOf<AActor> EquipmentClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FBox RequiredClearance = FBox(ForceInit);

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TArray<FName> Tags;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<AActor> Requester;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostCommittedEvent
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FName Id;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FGuid Source;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FGuid Transaction;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    int32 SchemaVersion = 1;
};

// Retain the saved object identity through streaming. Resolve never loads a cell,
// matches by location or accepts an actor from another world.
USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostActorBinding
{
    GENERATED_BODY()

    UPROPERTY(SaveGame, BlueprintReadOnly) FGuid Id;
    UPROPERTY(SaveGame) FSoftObjectPath ActorPath;
    UPROPERTY(SaveGame) FSoftClassPath ActorClass;

    bool IsBound() const { return Id.IsValid(); }
    bool Bind(const AActor* Actor, UWorld* World);
    AActor* Resolve(UWorld* World, AActor* SavedReference = nullptr) const;
    bool Matches(const AActor* Actor, const UWorld* World) const;
    bool SerializeFromMismatchedTag(const FPropertyTag& Tag, FStructuredArchive::FSlot Slot);
};

template<> struct TStructOpsTypeTraits<FOutpostActorBinding> : TStructOpsTypeTraitsBase2<FOutpostActorBinding>
{
    enum { WithStructuredSerializeFromMismatchedTag = true };
};

UENUM(BlueprintType)
enum class EOutpostShipmentAction : uint8
{
    None,
    NativePhase,
    TrialPhase,
    Order
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostRoute
{
    GENERATED_BODY()

    // One alternative for producing or unlocking the enclosing definition.
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> Requires;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostOrderItem
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftClassPtr<class UFGItemDescriptor> Item;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Amount = 0;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostDefinition
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Handler;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 HandlerVersion = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 StructuralRevision = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> Requires;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FOutpostRoute> Routes;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bEntry = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bRequired = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Layout;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> RequiredPorts;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> PhysicalPorts;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FBox Bounds = FBox(ForceInit);
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Target;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Field;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Track;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> Before;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> After;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bEndsTrack = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) EOutpostShipmentAction Shipment = EOutpostShipmentAction::None;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 NativePhase = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Order;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Movement;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftClassPtr<class UFGSchematic> Schematic;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSoftClassPtr<class UFGGamePhase> TrialPhaseClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TrialAfterNative = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float TrialPriorityOffset = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FOutpostOrderItem> ShipmentCost;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Title;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostPlanOffer
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) FOutpostPack Pack;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Campaign;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ExtendsCampaign;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TMap<FName, int32> Capabilities;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FOutpostDefinition> Definitions;
};

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostPlanStamp
{
    GENERATED_BODY()

    UPROPERTY(SaveGame, BlueprintReadOnly) FName Campaign;
    UPROPERTY(SaveGame, BlueprintReadOnly) FString Structure;
    UPROPERTY(SaveGame, BlueprintReadOnly) int32 Schema = 2;

    bool IsBound() const { return !Structure.IsEmpty(); }
    bool Matches(const FOutpostPlanStamp& Other) const;
    bool SerializeFromMismatchedTag(const FPropertyTag& Tag, FStructuredArchive::FSlot Slot);
};

template<> struct TStructOpsTypeTraits<FOutpostPlanStamp> : TStructOpsTypeTraitsBase2<FOutpostPlanStamp>
{
    enum { WithStructuredSerializeFromMismatchedTag = true };
};

struct FACTORYOUTPOST_API FOutpostResolvedPlan
{
    FOutpostPlanStamp Stamp;
    TArray<FName> Providers;
    TArray<FOutpostDefinition> Definitions;
    TSet<FName> Reachable;
    const FOutpostDefinition* Find(FName Id) const;
    TArray<const FOutpostDefinition*> Track(FName Id) const;
};

struct FACTORYOUTPOST_API FOutpostHandler
{
    FName Id;
    FName Owner;
    int32 Version = 1;
    // Preparation must be read-only. Apply and Undo own only this definition's effects.
    TFunction<bool(const FOutpostDefinition&, FString&)> Prepare;
    TFunction<bool(const FOutpostDefinition&, FString&)> Apply;
    TFunction<void(const FOutpostDefinition&)> Undo;
};


enum class EOutpostSettingType : uint8 { Number, Structured };
struct FACTORYOUTPOST_API FOutpostSetting
{
    FName Id;
    FString Section, Label, Help, Default;
    EOutpostSettingType Type = EOutpostSettingType::Structured;
    double Minimum = 0., Maximum = 1.;
    TFunction<FString()> Read;
    TFunction<bool(FString&, FString&)> Normalize;
    TFunction<bool(const FString&, FString&)> Validate, Write;
    TFunction<TFunction<void()>()> CaptureUndo;
    TFunction<void()> NotifyCommitted;
};

// Consumer module installs one process-wide adapter before game instance
// construction. It must outlive all participating worlds. All state is per world.
class FACTORYOUTPOST_API IOutpostPlanBridge
{
public:
    virtual ~IOutpostPlanBridge() = default;
    virtual FName Selection() const = 0;
    virtual bool Offer(UWorld*, const FOutpostPlanOffer&, FString&) = 0;
    virtual bool Handler(UWorld*, FOutpostHandler, FString&) = 0;
    virtual bool Finish(UWorld*, FString&) = 0;
    virtual bool Read(UWorld*, FOutpostResolvedPlan* FirstSnapshot) const = 0;
    virtual bool Applied(UWorld*) const = 0;
    virtual bool Knows(UWorld*, FName) const = 0;
    virtual void Reject(UWorld*, const FString&) = 0;
    virtual void Committed(UWorld*, const FOutpostCommittedEvent&) = 0;
    virtual void Settings(UWorld*, TArray<FOutpostSetting>) = 0;
    virtual void Transport(UGameInstance*) = 0;
    virtual void Open(APlayerController*) = 0;
    virtual UClass* MountClass() const = 0;
};

UCLASS()
class FACTORYOUTPOST_API UOutpostPlan final : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    static constexpr int32 ContractVersion = 1;
    static bool Install(IOutpostPlanBridge& Adapter);
    static void Remove(IOutpostPlanBridge& Adapter);
    static IOutpostPlanBridge* Bridge();
    static const TCHAR* StartupSection();
    static FName StartupSelection();
    static FOutpostPlanOffer NativeProvider(FName Plugin,FName Capability);
    bool RegisterProvider(const FOutpostPlanOffer& Offer,FString& Error);
    bool RegisterHandler(FOutpostHandler Handler,FString& Error);
    bool Finish(FString& Error);
    const FOutpostResolvedPlan* GetPlan() const;
    bool HasApplied() const;
    bool KnowsCampaign(FName Id) const;
    void RejectAppliedWorld(const FString& Reason);
    void PublishCommitted(const FOutpostCommittedEvent& Event);
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
private:
    bool ResolveLocal(FString& Error);
    TMap<FName,FOutpostPlanOffer> Offers;
    TMap<FName,FOutpostHandler> Handlers;
    TArray<int32> Applied;
    FString Failure;
    mutable FOutpostResolvedPlan View;
    bool bClosed = false;
    bool bReady = false;
};
