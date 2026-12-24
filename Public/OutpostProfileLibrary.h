#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OutpostProfile.h"
#include "OutpostProfileLibrary.generated.h"

UCLASS()
class FACTORYOUTPOST_API UOutpostProfileLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Factory Outpost|Settings", meta=(DefaultToSelf="Outer"))
    static UOutpostProfile* MakeVanillaProfile(UObject* Outer);
};
