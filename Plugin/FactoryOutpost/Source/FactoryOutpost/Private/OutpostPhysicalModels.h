#pragma once
#include "CoreMinimal.h"
class UOutpostProfile;

struct FOutpostModelPart
{
    FName Id;
    FString Asset;
    FTransform Local;
    bool VisualOnly = false;
};
TArray<FOutpostModelPart> OutpostModelParts(bool Hub, bool Docked, const UOutpostProfile* Profile);
