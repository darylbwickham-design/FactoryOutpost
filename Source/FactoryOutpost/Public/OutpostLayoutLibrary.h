#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FGClearanceData.h"
#include "OutpostLayoutLibrary.generated.h"

USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostAnchor
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FTransform LocalTransform;
};

UCLASS()
class FACTORYOUTPOST_API UOutpostLayoutLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    // Connector transforms in the deck frame. The native belt centre is 100 cm above it.
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Layout")
    static TArray<FOutpostAnchor> GetConveyorAnchors(float ConnectorHeight);
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Layout")
    static TArray<FOutpostAnchor> GetWorkshopAnchors();
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Layout")
    static TArray<FOutpostAnchor> GetEquipmentAnchors();
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Layout")
    static FTransform ToWorld(const FOutpostAnchor& Anchor, const FTransform& Deck);
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Layout")
    static TArray<FFGClearanceData> GetBuildingClearance(bool Hub, const class UOutpostProfile* Profile);
    static bool FitPlatformToTerrain(AActor& Preview, const UOutpostProfile* Profile, bool AllowMove);
    static int32 GetMotionStageCount();
    static float GetMotionEnd(int32 Stage);
};
