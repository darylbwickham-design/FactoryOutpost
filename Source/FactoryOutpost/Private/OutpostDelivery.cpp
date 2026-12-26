#include "OutpostDelivery.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Buildables/FGBuildableStorage.h"
#include "FGGamePhaseManager.h"
#include "FGInventoryComponent.h"
#include "GameFramework/PlayerController.h"

AFGBuildableStorage* FOutpostDelivery::TargetStorage(APlayerController* Player, float Reach)
{
    if (!IsValid(Player) || !Player->HasAuthority() || !Player->GetWorld() || !Player->GetPawn() ||
        !FMath::IsFinite(Reach) || Reach <= 0.f) return nullptr;
    FVector Eye;
    FRotator View;
    Player->GetPlayerViewPoint(Eye, View);
    FHitResult Hit;
    Player->GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + View.Vector() * Reach, ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(OutpostStorageTarget), false, Player->GetPawn()));
    return Cast<AFGBuildableStorage>(Hit.GetActor());
}

UFGInventoryComponent* FOutpostDelivery::LinkedInventory(UWorld* World, AFGBuildableStorage* Storage,
    const FVector& Intake, double Range)
{
    if (!World || !IsValid(Storage) || Storage->GetWorld() != World || !Storage->HasAuthority() ||
        Storage->IsActorBeingDestroyed() || Storage->GetIsDismantled() || Storage->IsAboutToBeDismantled() ||
        Storage->IsBuildableInsideBlueprintDesigner() || !FMath::IsFinite(Range) || Range <= 0.0 ||
        Intake.ContainsNaN() || FVector::DistSquared(Intake, Storage->GetActorLocation()) >= FMath::Square(Range))
        return nullptr;
    return Storage->GetStorageInventory();
}

int32 FOutpostDelivery::PayNative(AFGBuildableSpaceElevator* Rift, UFGInventoryComponent* Inventory,
    UFGGamePhase* Expected, TSubclassOf<UFGItemDescriptor> Item)
{
    if (!IsValid(Rift) || !Rift->HasAuthority() || Rift->GetIsDismantled() || !IsValid(Inventory) ||
        Rift->GetWorld() != Inventory->GetWorld() || !Expected || !Item ||
        Rift->GetSpaceElevatorState() != ESpaceElevatorState::ESES_Load) return 0;
    auto* Phases = AFGGamePhaseManager::Get(Rift->GetWorld());
    if (!Phases || Phases->GetTargetGamePhase() != Expected) return 0;
    const int32 Slot = Inventory->FindFirstIndexWithItemType(Item);
    if (Slot < 0) return 0;
    TArray<FRemainingPhaseCost> Due;
    Phases->GetRemainingPhaseCosts(Due);
    const auto* Row = Due.FindByPredicate([Item](const auto& Entry) { return Entry.ItemClass == Item; });
    if (!Row || Row->RemainingCost <= 0) return 0;
    const int32 Before = Inventory->GetNumItems(Item);
    Rift->PayOffFromInventory(Inventory, Slot);
    return FMath::Clamp(Before - Inventory->GetNumItems(Item), 0, Row->RemainingCost);
}
