#pragma once
#include "CoreMinimal.h"
#include "OutpostSettlement.generated.h"

// Only a successful authority decision creates a new installed pose.
USTRUCT(BlueprintType)
struct FACTORYOUTPOST_API FOutpostSettlement
{
    GENERATED_BODY()
    UPROPERTY(SaveGame, BlueprintReadOnly) int32 Installed=INDEX_NONE;
    UPROPERTY(SaveGame, BlueprintReadOnly) int32 Pending=INDEX_NONE;
    UPROPERTY(SaveGame, BlueprintReadOnly) int64 Revision=0;
    UPROPERTY(BlueprintReadOnly) FString Obstruction;
};
