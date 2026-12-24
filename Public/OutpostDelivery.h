#pragma once
#include "CoreMinimal.h"

class AFGBuildableStorage;
class AFGBuildableSpaceElevator;
class APlayerController;
class UFGInventoryComponent;
class UFGItemDescriptor;
class UFGGamePhase;

struct FACTORYOUTPOST_API FOutpostDelivery
{
    static AFGBuildableStorage* TargetStorage(APlayerController* Player, float Reach = 1500.f);
    static UFGInventoryComponent* LinkedInventory(UWorld* World, AFGBuildableStorage* Storage,
        const FVector& Intake, double Range);
    static int32 PayNative(AFGBuildableSpaceElevator* Rift, UFGInventoryComponent* Inventory,
        UFGGamePhase* Expected, TSubclassOf<UFGItemDescriptor> Item);
};
