#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostInputLibrary.generated.h"

UCLASS()
class FACTORYOUTPOST_API UOutpostInputLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    // Preserve native input objects, inventories and collection logic when changing their positions.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Inputs")
    static bool MoveInputs(class AFGBuildableSpaceElevator* Elevator,
        const TArray<FOutpostAnchor>& Anchors, const FTransform& Frame, TArray<FString>& Errors);
};
