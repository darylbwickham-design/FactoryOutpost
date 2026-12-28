#pragma once

#include "CoreMinimal.h"

class AActor;
class AFGFallingGiftBundle;

// A read-only preflight plans the same landing sites as an authoritative retry.
namespace OutpostGifts
{
    bool Clear(AActor& Owner, const FTransform& Deck, TArray<AFGFallingGiftBundle*>& Gifts,
        bool bCommit, FString& Reason);
}
