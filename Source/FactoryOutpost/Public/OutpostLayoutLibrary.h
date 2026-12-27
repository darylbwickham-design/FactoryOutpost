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
    // Deck-local box frames, with half-extents in scale (cm).
    UFUNCTION(BlueprintPure, Category="Factory Outpost|Layout")
    static TArray<FTransform> GetSettledBoxes(int32 Pose);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Layout")
    static bool CanSettle(AActor* Installation,int32 Pose,FString& Reason);
    static bool FitPlatformToTerrain(AActor& Preview, const UOutpostProfile* Profile, bool AllowMove);
    static int32 GetMotionStageCount();
    static float GetMotionEnd(int32 Stage);
};
