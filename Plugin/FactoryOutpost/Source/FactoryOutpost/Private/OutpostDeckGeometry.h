#pragma once

#include "OutpostPhysicalModels.h"

class AActor;

struct FOutpostDeckPart : FOutpostModelPart
{
    int32 Kind = 0;
    int32 Index = 0;
};

FTransform OutpostDeckFrame(const AActor& Owner);
TArray<FOutpostDeckPart> OutpostDeckParts(const AActor& Owner, const FTransform& Deck, bool Hub, bool Docked);
