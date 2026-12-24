#include "OutpostRiftHologram.h"
#include "OutpostCarrierComponent.h"
#include "OutpostPreviewComponent.h"
#include "OutpostWorldState.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableHubTerminal.h"
#include "Buildables/FGBuildableCalendar.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
#include "FGFactorySettings.h"
#include "FGGameState.h"
#include "FGConstructDisqualifier.h"

AOutpostRiftHologram::AOutpostRiftHologram()
{
    // Our preview already includes a full-size inlet at each visible connector.
    mUseConveyorConnectionFrameMesh = false;
}

static bool RiftRule(const UObject* Context,EOutpostFeature Feature)
{
    const auto* State=AOutpostWorldState::Get(Context);
    const auto* Profile=State?State->GetBuildingProfile():nullptr;
    return !Profile || Profile->IsFeatureEnabled(Feature);
}

AFGBuildableTradingPost* AOutpostRiftHologram::CentreHit(const FHitResult& Hit) const
{
    if (!RiftRule(this,EOutpostFeature::RiftCentreSnap)) return nullptr;
    auto* Hub = Cast<AFGBuildableTradingPost>(Hit.GetActor());
    if (!IsValid(Hub) || !Hit.bBlockingHit || Hub->GetIsDismantled() || Hub->IsAboutToBeDismantled()
        || Hub->IsBuildableInsideBlueprintDesigner() || GetBlueprintDesigner()) return nullptr;
    const auto* Carrier = Hub->FindComponentByClass<UOutpostCarrierComponent>();
    if (!Carrier || Carrier->IsBeingRemoved()) return nullptr;
    // Match the central well in deck space, including when the Outpost has been rotated.
    const FVector Local = Carrier->GetDeckFrame().InverseTransformPosition(Hit.ImpactPoint);
    return Local.SizeSquared2D() <= FMath::Square(1550.) && FMath::Abs(Local.Z) <= 190. ? Hub : nullptr;
}

bool AOutpostRiftHologram::IsValidHitResult(const FHitResult& Hit) const
{
    // A locked snap keeps its support when the player's aim moves off the deck.
    return (IsHologramLocked() && UOutpostPreviewComponent::DockTarget(this)) ||
        CentreHit(Hit) || Super::IsValidHitResult(Hit);
}

bool AOutpostRiftHologram::SnapToCentre(const FHitResult& Hit)
{
    if (IsHologramLocked() && UOutpostPreviewComponent::DockTarget(this)) return true;
    auto* Hub = CentreHit(Hit);
    if (!Hub) return false;
    mSnappedBuilding = Hub;
    mSnappedFloor = nullptr;
    // Both carriers add their own 190 cm deck offset. Align the actor origins exactly once.
    SetActorLocationAndRotation(Hub->GetActorLocation(), Hub->GetActorQuat());
    return true;
}

bool AOutpostRiftHologram::TrySnapToActor(const FHitResult& Hit)
{
    if (SnapToCentre(Hit)) return true;
    if (Cast<AFGBuildableTradingPost>(mSnappedBuilding)) mSnappedBuilding = nullptr;
    return Super::TrySnapToActor(Hit);
}

void AOutpostRiftHologram::SetHologramLocationAndRotation(const FHitResult& Hit)
{
    // The Build Gun also uses the direct placement path with guideline snapping off.
    if (SnapToCentre(Hit)) return;
    if (Cast<AFGBuildableTradingPost>(mSnappedBuilding)) mSnappedBuilding = nullptr;
    Super::SetHologramLocationAndRotation(Hit);
}

void AOutpostRiftHologram::GetIgnoredClearanceActors(TSet<AActor*>& Ignored) const
{
    Super::GetIgnoredClearanceActors(Ignored);
    auto* Hub = UOutpostPreviewComponent::DockTarget(this);
    if (!Hub) return;
    // Ignore only the matching deck and its own native fittings. Nearby factories,
    // already-built elevators and workshop occupants still participate in clearance.
    Ignored.Add(Hub);
    const auto* Carrier = Hub->FindComponentByClass<UOutpostCarrierComponent>();
    if (Carrier)
    {
        const FTransform Deck = Carrier->GetDeckFrame();
        for (TActorIterator<AFGCharacterPlayer> It(GetWorld()); It; ++It)
        {
            const FVector Local = Deck.InverseTransformPosition(It->GetActorLocation());
            // Keep the well, deck arms, elevated players and blocked Hubs subject to native clearance.
            const double R2 = Local.SizeSquared2D();
            if (Local.Z >= 0. && Local.Z <= 210. && R2 >= FMath::Square(755.) && R2 <= FMath::Square(1480.))
                Ignored.Add(*It);
        }
    }
    const auto Include = [&Ignored](AActor* Actor) { if (IsValid(Actor)) Ignored.Add(Actor); };
    Include(Hub->mHubTerminal);
    Include(Hub->mWorkBench);
    Include(Hub->mStorage);
    Include(Hub->mLocker);
    Include(Hub->mPioneerPotty);
    Include(Hub->mCalendar);
    Include(Hub->mMiniGame);
    for (const auto& Generator : Hub->mGenerators) Include(Generator.Get());
}

void AOutpostRiftHologram::CheckValidFloor()
{
    if (!UOutpostPreviewComponent::DockTarget(this))
    {
        if (!RiftRule(this,EOutpostFeature::RiftIndependentPlacement))
            AddConstructDisqualifier(UFGCDOutpostCentreRequired::StaticClass());
        Super::CheckValidFloor();
    }
}

AActor* AOutpostRiftHologram::Construct(TArray<AActor*>& OutChildren, FNetConstructionID ConstructionID)
{
    auto* Target=UOutpostPreviewComponent::DockTarget(this);
    if (Target ? !RiftRule(this,EOutpostFeature::RiftCentreSnap) :
        !RiftRule(this,EOutpostFeature::RiftIndependentPlacement)) return nullptr;
    if (auto* Hub = Cast<AFGBuildableTradingPost>(mSnappedBuilding))
        if (Hub != UOutpostPreviewComponent::DockTarget(this)) return nullptr;

    // Only a successful native elevator build can count. The inherited Blueprint owns
    // Project Assembly, build effects and the story event. Never replay those on load.
    AActor* Built = Super::Construct(OutChildren, ConstructionID);
    auto* Rift = Cast<AFGBuildableSpaceElevator>(Built);
    if (IsValid(Rift) && Rift->HasAuthority() && !Rift->IsBuildableInsideBlueprintDesigner()
        && !GetBlueprintDesigner() && Rift->FindComponentByClass<UOutpostCarrierComponent>())
    {
        if (auto* OutpostState = AOutpostWorldState::Get(Rift)) OutpostState->BeginRiftDeployment(Rift);
        auto* State = Rift->GetWorld()->GetGameState<AFGGameState>();
        if (State && !State->IsSpaceElevatorBuilt()) State->SetIsSpaceElevatorBuilt(true);
    }
    return Built;
}

static bool OutpostPortEnabled(const UOutpostProfile* Profile, const TArray<FOutpostAnchor>& Anchors,
    const FVector& ActorLocalPosition)
{
    if (!Profile) return false;
    const FVector DeckPosition = ActorLocalPosition - FVector(0,0,190);
    const FOutpostAnchor* Nearest = nullptr;
    double Best = TNumericLimits<double>::Max();
    for (const auto& Anchor : Anchors)
    {
        const double Distance = FVector::DistSquared(Anchor.LocalTransform.GetLocation(), DeckPosition);
        if (Distance < Best)
        {
            Best = Distance;
            Nearest = &Anchor;
        }
    }
    return Nearest && Profile->IsInputEnabled(Nearest->Id);
}

TArray<UFGFactoryConnectionComponent*> AOutpostRiftHologram::GetRelevantFactoryConnectionsForGuidelines() const
{
    auto Connections = Super::GetRelevantFactoryConnectionsForGuidelines();
    const auto* State = AOutpostWorldState::Get(this);
    const auto* Profile = State ? State->GetBuildingProfile() : nullptr;
    const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
    Connections.RemoveAll([&](const UFGFactoryConnectionComponent* Port)
    {
        return !Port || !OutpostPortEnabled(Profile, Anchors,
            GetActorTransform().InverseTransformPosition(Port->GetComponentLocation()));
    });
    return Connections;
}

void AOutpostRiftHologram::UpdateInletPreview(const UOutpostProfile* Profile)
{
    const auto* Settings = UFGFactorySettings::Get();
    if (!Settings) return;
    const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
    TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
    for (auto* Mesh : Meshes)
    {
        const UStaticMesh* Asset = Mesh->GetStaticMesh();
        if (!Asset || Mesh->ComponentHasTag(TEXT("FactoryOutpost.Preview"))) continue;
        if (Asset == Settings->mDefaultConveyorConnectionArrowMesh ||
            Asset == Settings->mDefaultConveyorConnectionFrameMesh)
        {
            Mesh->ComponentTags.AddUnique(TEXT("FactoryOutpost.PreviewGuide"));
            const FVector Local = GetActorTransform().InverseTransformPosition(Mesh->GetComponentLocation());
            Mesh->SetHiddenInGame(!OutpostPortEnabled(Profile, Anchors, Local));
        }
    }
}
