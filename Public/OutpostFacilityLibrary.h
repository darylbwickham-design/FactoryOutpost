#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutpostProfile.h"
#include "OutpostFacilityLibrary.generated.h"

UCLASS()
class FACTORYOUTPOST_API UOutpostFacilityLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Facilities")
    static bool ValidateFacilityOverrides(class AFGBuildableTradingPost* Hub,
        const UOutpostProfile* Profile, TArray<FString>& Errors);
    // Apply only explicit off rules. The native trading post determines normal availability.
    // Inventory and port checks run before any actor is changed.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Factory Outpost|Facilities")
    static bool ApplyFacilityOverrides(class AFGBuildableTradingPost* Hub,
        const UOutpostProfile* Profile, TArray<FString>& Errors);
    // Reconstructs presentation on both authority and clients from committed world rules.
    static void RefreshFacilityPresentation(class AFGBuildableTradingPost* Hub, const UOutpostProfile* Profile);
};
