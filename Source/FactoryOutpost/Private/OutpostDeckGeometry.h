#pragma once

#include "OutpostPhysicalModels.h"

class AActor;

struct FOutpostDeckPart : FOutpostModelPart
{
    int32 Kind = 0;
    int32 Index = 0;
};

// The entrance fittings are outside ordinary clearance. Check only their own volume.
bool OutpostEntrances(const AActor& Owner, const FTransform& Deck, TArray<FOutpostDeckPart>* Parts);
void OutpostRegisterLadder(AActor& Owner, const FTransform& Deck, const FOutpostDeckPart& Part);
void OutpostRetireLadders(AActor& Owner);
FTransform OutpostDeckFrame(const AActor& Owner);
TArray<FOutpostDeckPart> OutpostDeckParts(const AActor& Owner, const FTransform& Deck, bool Hub, bool Docked);
