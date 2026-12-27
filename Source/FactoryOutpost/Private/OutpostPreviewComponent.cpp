#include "OutpostPreviewComponent.h"
#include "OutpostWorldState.h"
#include "OutpostProvider.h"
#include "OutpostCarrierComponent.h"
#include "OutpostPhysicalModels.h"
#include "OutpostDeckGeometry.h"
#include "OutpostRiftHologram.h"
#include "Hologram/FGHologram.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Components/StaticMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"

static void HideNativePreview(AFGHologram& Hologram)
{
    TInlineComponentArray<UMeshComponent*> Meshes(&Hologram);
    for (auto* Mesh : Meshes)
        if (!Mesh->ComponentHasTag(TEXT("FactoryOutpost.Preview")) &&
            !Mesh->ComponentHasTag(TEXT("FactoryOutpost.PreviewGuide")))
            Mesh->SetHiddenInGame(true, false);
    for (auto* Child : Hologram.GetHologramChildren())
        if (IsValid(Child)) HideNativePreview(*Child);
}

bool UOutpostPreviewComponent::IsOutpostPreview(const AFGHologram* Hologram)
{
    const UClass* Class=Hologram?Hologram->GetBuildClass().Get():nullptr;
    return Class && Class->GetPathName().StartsWith(TEXT("/FactoryOutpost/Buildings/Build_"))
        && (Class->IsChildOf(AFGBuildableTradingPost::StaticClass()) || Class->IsChildOf(AFGBuildableSpaceElevator::StaticClass()));
}

AFGBuildableTradingPost* UOutpostPreviewComponent::DockTarget(const AFGHologram* Hologram)
{
    if (!IsOutpostPreview(Hologram) || !Hologram->GetBuildClass()->IsChildOf(AFGBuildableSpaceElevator::StaticClass())) return nullptr;
    for (TActorIterator<AFGBuildableTradingPost> It(Hologram->GetWorld());It;++It)
        if (!It->IsAboutToBeDismantled() && !It->IsBuildableInsideBlueprintDesigner()
            && UOutpostCarrierComponent::IsAlignedWithHub(Hologram,*It))
            return *It;
    return nullptr;
}

void UOutpostPreviewComponent::Prepare(AFGHologram* Hologram)
{
    if (!IsOutpostPreview(Hologram)) return;
    const auto* State=AOutpostWorldState::Get(Hologram);
    const auto* Profile=State?State->GetBuildingProfile():nullptr;
    if (auto* Rift=Cast<AOutpostRiftHologram>(Hologram)) Rift->UpdateInletPreview(Profile);
    const bool Hub=Hologram->GetBuildClass()->IsChildOf(AFGBuildableTradingPost::StaticClass());
    if (const auto* Field=FindFProperty<FArrayProperty>(AFGHologram::StaticClass(),TEXT("mClearanceData")))
        *Field->ContainerPtrToValuePtr<TArray<FFGClearanceData>>(Hologram)=UOutpostLayoutLibrary::GetBuildingClearance(Hub,Profile);
}

void UOutpostPreviewComponent::Refresh(AFGHologram* Hologram)
{
    if (!IsOutpostPreview(Hologram)) return;
    auto* Component=Hologram->FindComponentByClass<UOutpostPreviewComponent>();
    if (!Component)
    {
        Component=NewObject<UOutpostPreviewComponent>(Hologram,NAME_None,RF_Transient);
        Hologram->AddInstanceComponent(Component);
        Component->RegisterComponent();
    }
    Component->Update();
}

void UOutpostPreviewComponent::Update()
{
    auto* Hologram=Cast<AFGHologram>(GetOwner());
    if (!IsOutpostPreview(Hologram)) return;
    const auto* State=AOutpostWorldState::Get(this);
    const auto* Profile=State?State->GetBuildingProfile():nullptr;
    if (!Profile) return;
    const bool Hub=Hologram->GetBuildClass()->IsChildOf(AFGBuildableTradingPost::StaticClass());
    if (GetNetMode()==NM_DedicatedServer) return;
    const bool Docked = DockTarget(Hologram)!=nullptr;
    const FTransform Deck = OutpostDeckFrame(*Hologram);
    auto Wanted = OutpostModelParts(Hub, Docked, Profile);
    auto DeckParts = OutpostDeckParts(*Hologram, Deck, Hub, Docked);
    const auto Pads=UOutpostLayoutLibrary::GetWorkshopAnchors();
    DeckParts.RemoveAll([&](const FOutpostDeckPart& Part) {
        return Part.Kind==11 || (Part.Kind==3 && UOutpostProviderLibrary::Control(this,false)==EOutpostControl::Disabled) || (Part.Kind==9 && !Profile->IsFeatureEnabled(EOutpostFeature::MilestoneShip))
            || (Part.Kind==4 && Pads.IsValidIndex(Part.Index) && !Profile->IsPadEnabled(Pads[Part.Index].Id));
    });
    Wanted.Append(MoveTemp(DeckParts));
    TSet<FName> WantedIds;
    for (const auto& Part:Wanted) WantedIds.Add(Part.Id);
    for (auto It=Parts.CreateIterator();It;++It)
        if (!WantedIds.Contains(It.Key()))
        { if (It.Value()) It.Value()->DestroyComponent(); It.RemoveCurrent(); }
    const TCHAR* MaterialName=Hologram->CanConstruct()?TEXT("mValidPlacementMaterial"):TEXT("mInvalidPlacementMaterial");
    UMaterialInterface* Material=nullptr;
    if (const auto* Field=FindFProperty<FObjectPropertyBase>(AFGHologram::StaticClass(),MaterialName))
        Material=Cast<UMaterialInterface>(Field->GetObjectPropertyValue_InContainer(Hologram));
    for (const auto& Part:Wanted)
    {
        auto& Mesh=Parts.FindOrAdd(Part.Id);
        if (!Mesh)
        {
            auto* Asset=LoadObject<UStaticMesh>(nullptr,*Part.Asset);
            if (!Asset) continue;
            Mesh=NewObject<UStaticMeshComponent>(Hologram,NAME_None,RF_Transient);
            Hologram->AddInstanceComponent(Mesh);
            Mesh->SetupAttachment(Hologram->GetRootComponent());
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(Asset);
            Mesh->ComponentTags.Add(TEXT("FactoryOutpost.Preview"));
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->RegisterComponent();
        }
        const FTransform Pose=Part.Local * Deck;
        if (!Mesh->GetComponentTransform().Equals(Pose)) Mesh->SetWorldTransform(Pose);
        Mesh->SetVisibility(!Hologram->IsHidden());
        if (Material) for (int32 I=0;I<Mesh->GetNumMaterials();++I) if (Mesh->GetMaterial(I)!=Material) Mesh->SetMaterial(I,Material);
    }
    if (!Wanted.IsEmpty() &&
        !Wanted.ContainsByPredicate([&](const auto& Part) { return !IsValid(Parts.FindRef(Part.Id)); }))
        HideNativePreview(*Hologram);
}
