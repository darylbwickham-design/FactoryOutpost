#include "OutpostCarrierComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "OutpostDeckGeometry.h"
#include "OutpostShell.h"
#include "OutpostMountHost.h"
#include "OutpostCampaignSite.h"
#include "OutpostCampaignFoundation.h"
#include "OutpostProfileLibrary.h"
#include "OutpostProvider.h"
#include "OutpostProviderRegistry.h"
#include "FGFactoryColoringTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "OutpostDisplay.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostInputLibrary.h"
#include "OutpostFacilityLibrary.h"
#include "OutpostWorldState.h"
#include "OutpostWorldSubsystem.h"
#include "OutpostPhysicalModels.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Buildables/FGBuildableHubTerminal.h"
#include "Buildables/FGBuildableCalendar.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "FGPlayerStartTradingPost.h"
#include "Engine/StaticMesh.h"
#include "FGGamePhaseManager.h"
#include "FGGamePhase.h"
#include "FGSchematicManager.h"
#include "FGFactoryConnectionComponent.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"
#include "OutpostSettingsRemoteCall.h"
#include "InputCoreTypes.h"
#include "GameFramework/GameStateBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogOutpostCarrier, Log, All);

bool UOutpostCarrierComponent::IsFeatureEnabled(EOutpostFeature Feature) const
{
    if (const auto* State = AOutpostWorldState::Get(this))
    {
        const auto* Profile = State->GetBuildingProfile();
        return Profile && Profile->IsFeatureEnabled(Feature);
    }
    return Feature != EOutpostFeature::LinkedStorage && Feature != EOutpostFeature::SharedDockMarker;
}

bool UOutpostCarrierComponent::CanApplyProfile(const UOutpostProfile* Profile, TArray<FString>& Errors) const
{
    Errors.Reset();
    if (!Profile || !Profile->Validate(Errors)) return false;
    if (!GetOwner()->HasAuthority()) Errors.Add(TEXT("Building changes require the server."));
    if (!ModelReady) Errors.Add(TEXT("Wait for the building model to finish loading."));
    if (auto* Hub = Cast<AFGBuildableTradingPost>(GetOwner()))
    {
        TArray<FString> FacilityErrors;
        UOutpostFacilityLibrary::ValidateFacilityOverrides(Hub, Profile, FacilityErrors);
        Errors.Append(FacilityErrors);
        if (!Profile->IsFeatureEnabled(EOutpostFeature::CraftBench))
        {
            bool Alternative = false;
            auto* BenchClass = LoadClass<AFGBuildable>(nullptr,
                TEXT("/Game/FactoryGame/Buildable/Factory/WorkBench/Build_WorkBench.Build_WorkBench_C"));
            for (TActorIterator<AFGBuildable> It(GetWorld()); It; ++It)
                if (BenchClass && *It != Hub->mWorkBench && It->IsA(BenchClass))
                    Alternative = true;
            if (!Alternative) Errors.Add(TEXT("Build an independent Craft Bench before disabling the integrated one."));
        }
        if (!Profile->IsFeatureEnabled(EOutpostFeature::Respawn))
        {
            bool Alternative = false;
            for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
                if (!It->IsA<AFGPlayerStartTradingPost>()) Alternative = true;
            if (!Alternative) Errors.Add(TEXT("No alternative player start is available."));
        }
    }
    if (auto* Elevator = Cast<AFGBuildableSpaceElevator>(GetOwner()))
    {
        if (!Elevator->GetInteractingPlayers().IsEmpty()) Errors.Add(TEXT("Close the Rift terminal before changing delivery features."));
        if (Elevator->GetSpaceElevatorState() != ESpaceElevatorState::ESES_Load)
            Errors.Add(TEXT("Wait for the current send to finish before changing delivery features."));
        TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(Elevator);
        UFGFactoryConnectionComponent::SortComponentList(Ports);
        const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
        if (Ports.Num() != 6) Errors.Add(TEXT("Rift does not expose its six native inputs."));
        else for (int32 I = 0; I < 6; ++I)
            if (!Profile->IsInputEnabled(Anchors[I].Id) && (Ports[I]->IsConnected() || Ports[I]->GetConnection()))
                Errors.Add(TEXT("Disconnect conveyor ") + Anchors[I].Id.ToString() + TEXT(" before disabling it."));
    }
    return Errors.IsEmpty();
}

void UOutpostCarrierComponent::RefreshFromSettings()
{
    PresentationDirty=true;
    if (ModelReady && !Removing) ApplyProfilePresentation();
}

UOutpostCarrierComponent::UOutpostCarrierComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

FTransform UOutpostCarrierComponent::GetDeckFrame() const
{
    return GetOwner() ? OutpostDeckFrame(*GetOwner()) : FTransform::Identity;
}

void UOutpostCarrierComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!Cast<AFGBuildableTradingPost>(GetOwner()) && !Cast<AFGBuildableSpaceElevator>(GetOwner()))
    {
        UE_LOG(LogOutpostCarrier, Error, TEXT("Carrier must be a native HUB or Space Elevator."));
        return;
    }
    // Native child actors and their replicated references can arrive after BeginPlay.
    if (GetOwner()->HasAuthority())
        if (auto* State=AOutpostWorldState::Get(this)) State->DiscoveryPending=true;
    if (Cast<AFGBuildableTradingPost>(GetOwner())) UOutpostMountHost::AttachToSite(GetOwner());
    GetWorld()->GetTimerManager().SetTimer(RefreshTimer, this, &UOutpostCarrierComponent::Refresh, .5f, true);
}

static bool AssembleDeck(AActor* BuildingOwner, const FTransform& Deck, bool Hub, bool Docked,
    TArray<TObjectPtr<UStaticMeshComponent>>& PhysicalParts, UMaterialInterface* Finish);

bool UOutpostCarrierComponent::BuildPhysicalDeck()
{
    const bool Hub = Cast<AFGBuildableTradingPost>(GetOwner()) != nullptr;
    if (GetNetMode()!=NM_DedicatedServer)
        if (auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/FactoryOutpost/Works/M_OutpostPaint.M_OutpostPaint")))
            DeckPaint=UMaterialInstanceDynamic::Create(Paint,this);
    return AssembleDeck(GetOwner(),GetDeckFrame(),Hub,IsDocked(),PhysicalParts,DeckPaint);
}

static bool AssembleDeck(AActor* BuildingOwner, const FTransform& Deck, bool Hub, bool Docked,
    TArray<TObjectPtr<UStaticMeshComponent>>& PhysicalParts, UMaterialInterface* Finish)
{
    const auto Parts = OutpostDeckParts(*BuildingOwner, Deck, Hub, Docked);
    TMap<FString, UStaticMesh*> Meshes;
    const auto WorkshopAnchors=UOutpostLayoutLibrary::GetWorkshopAnchors();
    for (const auto& Part : Parts)
    {
        if (Meshes.Contains(Part.Asset)) continue;
        auto* Mesh = LoadObject<UStaticMesh>(nullptr, *Part.Asset);
        // Do not suppress the native exterior if any required physical asset is missing.
        if (!Mesh) return false;
        Meshes.Add(Part.Asset, Mesh);
    }
    auto* Paint = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/FactoryOutpost/Works/M_OutpostPaint.M_OutpostPaint"));
    if (Finish) Paint=Finish;
    for (const auto& Part : Parts)
    {
        if (Part.Kind==11) { OutpostRegisterLadder(*BuildingOwner,Deck,Part); continue; }
        auto* Component = NewObject<UStaticMeshComponent>(BuildingOwner, NAME_None, RF_Transient);
        BuildingOwner->AddInstanceComponent(Component);
        Component->SetupAttachment(BuildingOwner->GetRootComponent());
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetStaticMesh(Meshes[Part.Asset]);
        if (Part.Kind==3) Component->ComponentTags.Add(TEXT("FactoryOutpost.Console"));
        if (Part.Kind==9) Component->ComponentTags.Add(TEXT("FactoryOutpost.ShipFoot"));
        if (Part.Kind==4 && WorkshopAnchors.IsValidIndex(Part.Index))
            Component->ComponentTags.Add(WorkshopAnchors[Part.Index].Id);
        Component->SetWorldTransform(Part.Local * Deck);
        Component->SetCollisionProfileName(TEXT("BlockAll"));
        Component->SetCollisionEnabled(Part.Kind == 0 || Part.Kind == 3 || Part.Kind >= 5 ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
        if (Part.Kind!=3) Component->SetCollisionResponseToChannel(ECC_GameTraceChannel13,ECR_Ignore);
        if (Part.Kind==3 && UOutpostProviderLibrary::Control(BuildingOwner,false)==EOutpostControl::Disabled)
        {
            Component->SetVisibility(false);
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        Component->SetGenerateOverlapEvents(false);
        Component->SetCanEverAffectNavigation(Part.Kind == 0 || Part.Kind==10);
        if (Paint) Component->SetMaterial(0, Paint);
        if (Part.Kind == 0 || Part.Kind == 2) Component->SetCustomPrimitiveDataFloat(20, 1.f);
        Component->ComponentTags.Add(TEXT("FactoryOutpost.Physical"));
        Component->RegisterComponent();
        PhysicalParts.Add(Component);
    }
    return !PhysicalParts.IsEmpty();
}

bool UOutpostCarrierComponent::IsAlignedWithHub(const AActor* Actor, const AFGBuildableTradingPost* Hub)
{
    if (!IsValid(Hub) || !IsValid(Actor) || Actor->GetWorld()!=Hub->GetWorld()) return false;
    const auto* Carrier = Hub->FindComponentByClass<UOutpostCarrierComponent>();
    return Carrier && !Carrier->Removing && !Hub->GetIsDismantled()
        && Hub->GetActorLocation().Equals(Actor->GetActorLocation(),1.)
        && Hub->GetActorRotation().Equals(Actor->GetActorRotation(),.1);
}

void UOutpostCarrierComponent::IncludeDockedRift(const AFGBuildableTradingPost* Hub, TArray<AActor*>& Children)
{
    if (!IsValid(Hub) || Hub->IsTemplate() || !IsValid(Hub->GetWorld()) ||
        !Hub->HasActorBegunPlay() || Hub->GetIsDismantled()) return;
    const auto* Carrier = Hub->FindComponentByClass<UOutpostCarrierComponent>();
    if (!IsValid(Carrier) || Carrier->Removing ||
        Carrier->GetOwner() != Hub || !Carrier->IsFeatureEnabled(EOutpostFeature::PackDockedRift)) return;
    // The native child list owns dismantle order and refunds, including mass dismantle.
    for (TActorIterator<AFGBuildableSpaceElevator> It(Hub->GetWorld()); It; ++It)
    {
        const auto* Rift = It->FindComponentByClass<UOutpostCarrierComponent>();
        if (IsValid(Rift) && !Rift->Removing &&
            Rift->GetOwner()==*It && !It->GetIsDismantled() && IsAlignedWithHub(*It,Hub))
            Children.AddUnique(*It);
    }
}

bool UOutpostCarrierComponent::IsDocked() const
{
    if (!Cast<AFGBuildableSpaceElevator>(GetOwner())) return false;
    for (TActorIterator<AFGBuildableTradingPost> It(GetWorld()); It; ++It)
        if (IsAlignedWithHub(GetOwner(),*It))
            return true;
    return false;
}

bool UOutpostCarrierComponent::RefreshAttachments()
{
    const auto* State = AOutpostWorldState::Get(this);
    const auto* Profile = State ? State->GetBuildingProfile() : nullptr;
    if (!Profile) return false;
    const auto Wanted = OutpostModelParts(Cast<AFGBuildableTradingPost>(GetOwner()) != nullptr, IsDocked(), Profile);
    TMap<FName,UStaticMesh*> Available;
    for (const auto& Part : Wanted)
        if (!ModelParts.Contains(Part.Id))
        {
            auto* Mesh = LoadObject<UStaticMesh>(nullptr,*Part.Asset);
            if (!Mesh) return false;
            Available.Add(Part.Id,Mesh);
        }
    for (auto It = ModelParts.CreateIterator(); It; ++It)
        if (!Wanted.ContainsByPredicate([&](const auto& Part) { return Part.Id == It.Key(); }))
        {
            It.Value()->DestroyComponent();
            It.RemoveCurrent();
        }
    for (const auto& Part : Wanted)
        if (!ModelParts.Contains(Part.Id))
        {
            auto* Component = NewObject<UStaticMeshComponent>(GetOwner(),NAME_None,RF_Transient);
            GetOwner()->AddInstanceComponent(Component);
            Component->SetupAttachment(GetOwner()->GetRootComponent());
            Component->SetMobility(EComponentMobility::Movable);
            Component->SetStaticMesh(Available.FindChecked(Part.Id));
            Component->SetWorldTransform(Part.Local * GetDeckFrame());
            Component->SetCollisionProfileName(TEXT("BlockAll"));
            Component->SetCollisionResponseToChannel(ECC_GameTraceChannel13,ECR_Ignore);
            if (DeckPaint && Part.Asset.StartsWith(TEXT("/FactoryOutpost/Models/")))
                Component->SetMaterial(0,DeckPaint);
            if (Part.VisualOnly)
            {
                Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Component->SetCanEverAffectNavigation(false);
            }
            Component->SetGenerateOverlapEvents(false);
            Component->ComponentTags.Add(TEXT("FactoryOutpost.Physical"));
            Component->ComponentTags.Add(Part.Id);
            Component->RegisterComponent();
            ModelParts.Add(Part.Id,Component);
        }
    return true;
}

static bool MoveService(AActor& Child, const FTransform& Deck, FVector Position, double Yaw)
{
    auto* Root = Child.GetRootComponent();
    if (!Root) return false;
    const FTransform Target = FTransform(FRotator(0., Yaw, 0.), Position, Child.GetActorScale3D()) * Deck;
    if (Child.GetActorTransform().Equals(Target, .01)) return true;
    Root->SetMobility(EComponentMobility::Movable);
    return Child.SetActorTransform(Target, false, nullptr, ETeleportType::TeleportPhysics);
}

// Use furniture geometry for positioning. Native use volumes can extend beyond the model.
static bool FitService(AActor* Child, const FTransform& Deck, const FVector& FloorCentre, double Yaw, bool Furniture)
{
    if (!IsValid(Child)) return false;
    FBox LocalBounds(ForceInit);
    TInlineComponentArray<UPrimitiveComponent*> Components(Child);
    for (const auto* Component : Components)
    {
        if (!Component->IsRegistered()) continue;
        if (Furniture)
        {
            const auto* Mesh = Cast<UStaticMeshComponent>(Component);
            if (!Mesh || !Mesh->GetStaticMesh() || !Mesh->GetName().StartsWith(TEXT("MainMesh"))) continue;
        }
        LocalBounds += Component->CalcBounds(Component->GetComponentTransform().GetRelativeTransform(
            Child->GetActorTransform())).GetBox();
    }
    if (!LocalBounds.IsValid || LocalBounds.GetSize().IsNearlyZero()) return false;
    const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Yaw));
    FVector Offset = LocalBounds.GetCenter();
    Offset.Z = LocalBounds.Min.Z;
    return MoveService(*Child, Deck, FloorCentre - Rotation.RotateVector(Offset * Child->GetActorScale3D()), Yaw);
}

static void FitDesk(AFGBuildableHubTerminal& Terminal, const FTransform& Deck)
{
    // The recovered screen slopes back toward +X. The native actor supplies its use
    // state, onboarding marker and HUB UI. The scene mesh already supplies the desk.
    if (!MoveService(Terminal, Deck, FVector(2172., -356., 194.), 0.)) return;
    static const FName DeskTag(TEXT("FactoryOutpost.HubDesk"));
    TInlineComponentArray<UPrimitiveComponent*> Components(&Terminal);
    UBoxComponent* Surface = nullptr;
    for (auto* Component : Components)
    {
        if (Component->ComponentHasTag(DeskTag))
            Surface = Cast<UBoxComponent>(Component);
        else
        {
            Component->SetVisibility(false, false);
            Component->SetHiddenInGame(true, false);
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
    }
    if (!Surface)
    {
        Surface = NewObject<UBoxComponent>(&Terminal, NAME_None, RF_Transient);
        Terminal.AddInstanceComponent(Surface);
        Surface->SetupAttachment(Terminal.GetRootComponent());
        Surface->SetMobility(EComponentMobility::Movable);
        Surface->ComponentTags.Add(DeskTag);
        Surface->SetRelativeLocationAndRotation(FVector(-12., 0., -50.), FRotator::ZeroRotator);
        Surface->InitBoxExtent(FVector(43., 90., 97.));
        Surface->SetCollisionObjectType(ECC_WorldDynamic);
        Surface->SetCollisionResponseToAllChannels(ECR_Ignore);
        // Satisfactory defines Interact as GameTraceChannel13.
        Surface->SetCollisionResponseToChannel(ECC_GameTraceChannel13, ECR_Block);
        Surface->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Surface->SetGenerateOverlapEvents(false);
        Surface->SetCanEverAffectNavigation(false);
        Surface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Surface->RegisterComponent();
    }
    Surface->SetCollisionEnabled(UOutpostProviderLibrary::Control(&Terminal,true)==EOutpostControl::Disabled?
        ECollisionEnabled::NoCollision:ECollisionEnabled::QueryOnly);
    TInlineComponentArray<USceneComponent*> Scene(&Terminal);
    for (auto* Component : Scene)
        if (Component->GetFName() == TEXT("HighlightEffectLocation"))
            Component->SetRelativeLocation(FVector::ZeroVector);
}

static void FitLocker(AActor& Locker, const FTransform& Deck)
{
    if (!MoveService(Locker, Deck, FVector(1890., -801., 49.), 0.)) return;
    static const FName VisualTag(TEXT("FactoryOutpost.LockerCabinet"));
    TInlineComponentArray<UStaticMeshComponent*> Meshes(&Locker);
    for (const auto* Mesh : Meshes)
        if (Mesh->ComponentHasTag(VisualTag)) return;
    auto* Asset = LoadObject<UStaticMesh>(nullptr,
        TEXT("/FactoryOutpost/Models/SM_OutpostLocker.SM_OutpostLocker"));
    if (!Asset) return;
    auto* Cabinet = NewObject<UStaticMeshComponent>(&Locker, NAME_None, RF_Transient);
    Locker.AddInstanceComponent(Cabinet);
    Cabinet->SetupAttachment(Locker.GetRootComponent());
    Cabinet->SetMobility(EComponentMobility::Movable);
    Cabinet->SetStaticMesh(Asset);
    Cabinet->ComponentTags.Add(VisualTag);
    Cabinet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cabinet->SetCanEverAffectNavigation(false);
    Cabinet->RegisterComponent();
}

static void HideHubDecor(AFGBuildableTradingPost& Hub)
{
    TInlineComponentArray<USceneComponent*> Fixtures(&Hub);
    for (auto* Fixture : Fixtures)
    {
        const bool Camera = Fixture->GetName().StartsWith(TEXT("HubCamera"));
        const bool Sign = Fixture->GetClass()->GetFName() == TEXT("BPWC_DaysSinceLastIncident_C");
        if (Fixture->GetName().Contains(TEXT("HighlightEffectLocation")))
        {
            Fixture->SetMobility(EComponentMobility::Movable);
            Fixture->SetWorldLocation(OutpostDeckFrame(Hub).TransformPosition(FVector(2172.,-356.,265.)));
        }
        if (!Camera && !Sign && !Fixture->IsA<ULightComponent>()) continue;
        Fixture->SetVisibility(false, false);
        Fixture->SetHiddenInGame(true, false);
        if (Camera && Fixture->IsActive()) Fixture->Deactivate();
        if (auto* Primitive = Cast<UPrimitiveComponent>(Fixture))
            Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    TArray<AActor*> Attached;
    Hub.GetAttachedActors(Attached, true, true);
    static TWeakObjectPtr<UClass> Toy;
    if (!Toy.IsValid()) Toy=FindObject<UClass>(nullptr,TEXT("/Game/FactoryGame/Buildable/Factory/TradingPost/InteractableProps/BP_NewtonsCradle.BP_NewtonsCradle_C"));
    if (Toy.IsValid())
        for (TActorIterator<AActor> It(Hub.GetWorld(),Toy.Get());It;++It)
            if (Attached.Contains(*It) || It->GetOwner()==&Hub)
            {
                It->SetActorHiddenInGame(true);
                It->SetActorEnableCollision(false);
            }
    for (auto* Actor : Attached)
    {
        if (!IsValid(Actor) || Actor->GetClass()->GetFName() != TEXT("Deco_TradingPost_C")) continue;
        Actor->SetActorHiddenInGame(true);
        Actor->SetActorEnableCollision(false);
        if (auto* Decoration = Cast<AFGBuildable>(Actor); Decoration && Decoration->DoesContainLightweightInstances_Native())
            if (auto* RemoveInstances = Decoration->FindFunction(TEXT("RemoveInstances")))
                Decoration->ProcessEvent(RemoveInstances, nullptr);
    }
}

void UOutpostCarrierComponent::FitHubServices()
{
    auto* Hub = Cast<AFGBuildableTradingPost>(GetOwner());
    if (!Hub) return;
    // The native terminal's mTradingPost is neither saved nor replicated. Reconstruct
    // it from the saved/replicated HUB child reference on every role, including reload.
    if (Hub->mHubTerminal && Hub->mHubTerminal->GetTradingPost() != Hub)
    {
        Hub->mHubTerminal->mTradingPost = Hub;
        if (Hub->HasAuthority()) Hub->SetupSubBuildingsDismantleRedirect();
    }
    const FTransform Deck = GetDeckFrame();
    constexpr double HubFloor = 6.;
    FitService(Hub->mWorkBench, Deck, FVector(1930., 767., HubFloor), 0., true);
    FitService(Hub->mStorage, Deck, FVector(2310., 854., HubFloor), 180., true);
    FitService(Hub->mPioneerPotty, Deck, FVector(2320., -827., HubFloor), 0., false);
    if (IsValid(Hub->mLocker)) FitLocker(*Hub->mLocker, Deck);
    if (IsValid(Hub->mHubTerminal)) FitDesk(*Hub->mHubTerminal, Deck);
    if (IsValid(Hub->mCalendar)) MoveService(*Hub->mCalendar, Deck, FVector(2455., 705., 187.), 90.);
    if (IsValid(Hub->mMiniGame)) MoveService(*Hub->mMiniGame, Deck, FVector(1728., 575., 145.), 0.);
    for (int32 I = 0; I < Hub->mGenerators.Num() && I < 2; ++I)
    {
        auto* Generator = Hub->mGenerators[I].Get();
        if (IsValid(Generator) && !FittedServices.Contains(Generator) &&
            FitService(Generator, Deck, FVector(3100., I == 0 ? -580. : 580., 10.), 90., false))
            FittedServices.Add(Generator);
    }
    TInlineComponentArray<UChildActorComponent*> Starts(Hub);
    int32 StartIndex = 0;
    for (auto* Start : Starts)
        if (Start->GetChildActorClass() && Start->GetChildActorClass()->IsChildOf(AFGPlayerStartTradingPost::StaticClass()))
        {
            Start->SetMobility(EComponentMobility::Movable);
            Start->SetWorldTransform(FTransform(FVector(1810., -360. + 240. * StartIndex++, 132.)) * GetDeckFrame());
        }
}

void UOutpostCarrierComponent::FitElevatorInputs()
{
    auto* Elevator = Cast<AFGBuildableSpaceElevator>(GetOwner());
    if (!Elevator || InputsFitted) return;
    const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
    if (Elevator->HasAuthority())
    {
        TArray<FString> Errors;
        InputsFitted = UOutpostInputLibrary::MoveInputs(Elevator, Anchors, GetDeckFrame(), Errors);
        for (const auto& Error : Errors) UE_LOG(LogOutpostCarrier, Warning, TEXT("%s"), *Error);
    }
    else
    {
        TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(Elevator);
        UFGFactoryConnectionComponent::SortComponentList(Ports);
        if (Ports.Num() != 6) return;
        for (int32 I = 0; I < 6; ++I)
        {
            Ports[I]->SetMobility(EComponentMobility::Movable);
            Ports[I]->SetWorldTransform(UOutpostLayoutLibrary::ToWorld(Anchors[I], GetDeckFrame()));
        }
        InputsFitted = true;
    }
}

void UOutpostCarrierComponent::RefreshBody()
{
    if (Removing || !GetWorld() || GetWorld()->bIsTearingDown) return;
    if (auto* State=AOutpostWorldState::Get(this)) State->ReconcileRift(*this);
}

void UOutpostCarrierComponent::Refresh()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_CarrierRefresh);
    if (Removing || !GetWorld() || GetWorld()->bIsTearingDown) return;
    const auto* Building = Cast<AFGBuildable>(GetOwner());
    if (!IsValid(Building) || Building->GetIsDismantled() || Building->IsActorBeingDestroyed())
    {
        BeginDismantle();
        return;
    }
    auto* Hub = Cast<AFGBuildableTradingPost>(GetOwner());
    auto* Elevator = Cast<AFGBuildableSpaceElevator>(GetOwner());
    if (!ModelReady)
    {
        if (PhysicalParts.IsEmpty() && !BuildPhysicalDeck()) return;
        if (!RefreshAttachments()) return;
        ModelReady = true;
        UE_LOG(LogOutpostCarrier, Display, TEXT("Native carrier model ready %s physicalParts=%d"),
            *GetOwner()->GetPathName(), PhysicalParts.Num());
    }
    if (Hub)
    {
        FitHubServices();
        if (Hub->HasAuthority() && GetWorld()->GetTimeSeconds()>=NextDecorCheck) AOutpostCampaignFoundation::UpdateCoveredHatchers(GetWorld());
    }
    if (Elevator) FitElevatorInputs();
    // Blueprint upgrade callbacks can re-show or replace the main stock mesh.
    // The native HUB skeleton is the ship and its docking mechanism. Keep its animation owner.
    const bool DecorDue=GetWorld()->GetTimeSeconds()>=NextDecorCheck;
    if (DecorDue || PresentationDirty || (Hub && Hub->IsTradingPostComplete()!=LastComplete))
    {
        TInlineComponentArray<UStaticMeshComponent*> Stock(GetOwner());
        for (auto* Mesh : Stock)
        {
            if (Mesh->ComponentTags.Contains(TEXT("FactoryOutpost.Physical"))) continue;
            // The native seasonal controller owns these decorations.
            if (Hub && (Mesh->GetName().Contains(TEXT("Ficsmas")) || Mesh->GetName().Contains(TEXT("Christmas")))) continue;
            Mesh->SetVisibility(false, false);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        TInlineComponentArray<USkeletalMeshComponent*> Skeletons(GetOwner());
        for (auto* Mesh : Skeletons)
        {
            if (Hub && Mesh->GetFName() == TEXT("MainMesh_skl"))
            {
                Mesh->SetMobility(EComponentMobility::Movable);
                // The cooked LowerBase underside is 203.55 cm above the skeletal pivot.
                const FTransform DockPose=FTransform(FRotator(0.,150.,0.),FVector(2450.,4243.52448,680.)) * GetDeckFrame();
                if (!Mesh->ComponentHasTag(TEXT("OutpostShipFitted")))
                {
                    Mesh->SetWorldTransform(DockPose);
                    Mesh->ComponentTags.Add(TEXT("OutpostShipFitted"));
                }
                if (GetNetMode()!=NM_DedicatedServer && Hub->IsTradingPostComplete() && IsFeatureEnabled(EOutpostFeature::MilestoneShip))
                {
                    Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPose;
                    Mesh->SetComponentTickEnabled(true);
                    Mesh->bPauseAnims=false;
                    if (auto* Manager=AFGSchematicManager::Get(Hub->GetWorld()))
                    {
                        const FName Away(TEXT("OutpostShipAway"));
                        const bool InFlight=!Manager->IsShipAtTradingPost();
                        if (Mesh->ComponentHasTag(Away)!=InFlight)
                        {
                            UE_LOG(LogOutpostCarrier,Display,TEXT("Milestone ship away=%d remaining=%.2f"),InFlight,Manager->GetTimeUntilShipReturn());
                            if (InFlight) Mesh->ComponentTags.Add(Away);
                            else Mesh->ComponentTags.Remove(Away);
                        }
                    }
                }
                else
                {
                    // Dedicated servers still own the ship body when it is enabled.
                    const bool Present=Hub->IsTradingPostComplete() && IsFeatureEnabled(EOutpostFeature::MilestoneShip);
                    if (!Present && !SavedShipCollision.IsSet()) SavedShipCollision=Mesh->GetCollisionEnabled();
                    Mesh->SetComponentTickEnabled(false);
                }
            }
            else if (Elevator)
            {
                Mesh->SetVisibility(false, false);
                Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            }
        }
        if (Hub) HideHubDecor(*Hub);
        NextDecorCheck=GetWorld()->GetTimeSeconds()+2.;
    }
    if (Hub && Hub->IsTradingPostComplete()!=LastComplete) PresentationDirty=true;
    if (Elevator && (IsDocked()!=LastDocked || !InputsFitted ||
        (DecorDue && LastDocked && !SuppressedMarker && IsFeatureEnabled(EOutpostFeature::SharedDockMarker)))) PresentationDirty=true;
    if (PresentationDirty) ApplyProfilePresentation();
    else if (Hub)
        if (const auto* WorldState=AOutpostWorldState::Get(this))
            UOutpostFacilityLibrary::RefreshFacilityPresentation(Hub,WorldState->GetBuildingProfile());
    const auto& Swatch=Building->GetCustomizationData_Native();
    bool SwatchChanged=AppliedColorSlot!=Swatch.ColorSlot || AppliedSwatch.Num()!=Swatch.Data.Num();
    for (int32 Index=0;!SwatchChanged && Index<AppliedSwatch.Num();++Index)
        SwatchChanged=AppliedSwatch[Index]!=Swatch.Data[Index];
    if (SwatchChanged && GetNetMode()!=NM_DedicatedServer)
    {
        AOutpostCampaignFoundation::ApplyEnamel(DeckPaint,Swatch);
        if (IsValid(Display)) AOutpostCampaignFoundation::ApplyEnamel(Display->GetRigPaint(),Swatch);
        AppliedColorSlot=Swatch.ColorSlot;
        AppliedSwatch.Reset(Swatch.Data.Num());
        for (float Value:Swatch.Data) AppliedSwatch.Add(Value);
    }
    if (Elevator) RefreshBody();
    if (!Elevator || GetNetMode() == NM_DedicatedServer) return;
    const auto* State = AOutpostWorldState::Get(this);
    const auto* Visual = State ? State->FindRiftVisual(Elevator) : nullptr;
    if (State && (!Visual || Visual->Serial == 0)) return;
    int32 Stage = VisualStage == INDEX_NONE ? 1 : VisualStage;
    if (Visual) Stage = Visual->FromStage;
    else if (auto* Phases = AFGGamePhaseManager::Get(GetWorld()))
    {
        const FString Phase = GetPathNameSafe(Phases->GetCurrentGamePhase());
        static const int32 Stages[] = {1,3,5,6,7,8,8,8};
        for (int32 I = 0; I < UE_ARRAY_COUNT(Stages); ++I)
            if (Phase == FString::Printf(TEXT("/Game/FactoryGame/GamePhases/GP_Project_Assembly_Phase_%d.GP_Project_Assembly_Phase_%d"), I, I))
                Stage = Stages[I];
        if (Phases->GetGameIsCompleted()) Stage = 8;
    }
    if (!IsValid(Display))
    {
        FActorSpawnParameters Spawn;
        Spawn.Owner = Elevator;
        Spawn.ObjectFlags |= RF_Transient;
        Display = GetWorld()->SpawnActor<AOutpostDisplay>(Spawn);
        if (!Display || !Display->InitializeDisplay(GetDeckFrame(), Stage, false))
        {
            ReleaseRiftDisplay();
            return;
        }
        VisualStage = Stage;
        AOutpostCampaignFoundation::ApplyEnamel(Display->GetRigPaint(),Swatch);
    }
    else if (Stage != VisualStage && !State)
    {
        Display->SetSettledStage(Stage);
        VisualStage = Stage;
    }
    if (PreviewStage != INDEX_NONE)
    {
        if (UOutpostPhaseOptions::IsEnabled(GetWorld())) return;
        PreviewStage = INDEX_NONE;
        if (Visual) Display->SetSettledStage(Visual->FromStage);
    }
    if (Visual)
        Display->PlayServerVisualTransition(Visual->FromStage, Visual->ToStage, Visual->StartServerSeconds);
}


bool UOutpostCarrierComponent::PreviewPhase(const FKey& Key)
{
    if (!IsValid(Display) || Removing) return false;
    const auto* State = AOutpostWorldState::Get(this);
    const auto* Visual = State ? State->FindRiftVisual(Cast<AFGBuildableSpaceElevator>(GetOwner())) : nullptr;
    const int32 Current = PreviewStage == INDEX_NONE ? (Visual ? Visual->ToStage : FMath::Max(0, VisualStage)) : PreviewStage;
    if (Key == EKeys::Home)
    {
        PreviewStage = 0;
        Display->SetSettledStage(0);
    }
    else if (Key == EKeys::PageDown)
    {
        PreviewStage = FMath::Max(0, Current - 1);
        Display->SetSettledStage(PreviewStage);
    }
    else if (Key == EKeys::PageUp || Key == EKeys::Insert || Key == EKeys::F10)
    {
        PreviewStage = Key == EKeys::F10 ? 8 : Key == EKeys::Insert ? FMath::Max(1, Current) : FMath::Min(8, Current + 1);
        Display->PlayVisualTransition(Key == EKeys::F10 ? 0 : PreviewStage - 1, PreviewStage, 0.f);
    }
    else if (Key == EKeys::End)
    {
        PreviewStage = Current;
        if (const auto* GS = GetWorld()->GetGameState()) Display->PlayPulse(GS->GetServerWorldTimeSeconds());
    }
    return true;
}

void UOutpostCarrierComponent::ApplyProfilePresentation()
{
    const auto* State = AOutpostWorldState::Get(this);
    const auto* Profile = State ? State->GetBuildingProfile() : nullptr;
    if (!Profile) return;
    if (!RefreshAttachments()) return;
    PresentationDirty=false;
    LastDocked=IsDocked();
    if (auto* Post=Cast<AFGBuildableTradingPost>(GetOwner())) LastComplete=Post->IsTradingPostComplete();
    const auto Workshop=UOutpostLayoutLibrary::GetWorkshopAnchors();
    for (const auto& Part:PhysicalParts)
        if (IsValid(Part))
        {
            if (Part->ComponentHasTag(TEXT("FactoryOutpost.ShipFoot")))
            {
                const bool Enabled = Profile->IsFeatureEnabled(EOutpostFeature::MilestoneShip);
                Part->SetVisibility(Enabled, false);
                Part->SetCollisionEnabled(Enabled ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
            }
            if (Part->ComponentTags.Num()<2) continue;
            for (const auto& Pad:Workshop)
                if (Part->ComponentHasTag(Pad.Id))
                    Part->SetVisibility(Profile->IsPadEnabled(Pad.Id),false);
        }
    if (const auto* Field=FindFProperty<FArrayProperty>(AFGBuildable::StaticClass(),TEXT("mClearanceData")))
        *Field->ContainerPtrToValuePtr<TArray<FFGClearanceData>>(GetOwner())=
            UOutpostLayoutLibrary::GetBuildingClearance(Cast<AFGBuildableTradingPost>(GetOwner())!=nullptr,Profile);
    if (auto* Hub = Cast<AFGBuildableTradingPost>(GetOwner()))
    {
        UOutpostFacilityLibrary::RefreshFacilityPresentation(Hub, Profile);
        TInlineComponentArray<USkeletalMeshComponent*> Ships(Hub);
        for (auto* Ship : Ships)
            if (Ship->GetFName() == TEXT("MainMesh_skl"))
            {
                const bool Present=Hub->IsTradingPostComplete() && Profile->IsFeatureEnabled(EOutpostFeature::MilestoneShip);
                Ship->SetVisibility(Present,false);
                if (!Present)
                {
                    if (!SavedShipCollision.IsSet()) SavedShipCollision=Ship->GetCollisionEnabled();
                    Ship->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Ship->SetComponentTickEnabled(false);
                }
                else if (SavedShipCollision.IsSet())
                {
                    Ship->SetCollisionEnabled(SavedShipCollision.GetValue());
                    SavedShipCollision.Reset();
                    Ship->SetComponentTickEnabled(GetNetMode()!=NM_DedicatedServer);
                }
            }
        if (Hub->HasAuthority())
        {
            TInlineComponentArray<UChildActorComponent*> Starts(Hub);
            for (auto* Start : Starts)
                if (Start->GetChildActorClass() && Start->GetChildActorClass()->IsChildOf(AFGPlayerStartTradingPost::StaticClass()))
                {
                    if (!Profile->IsFeatureEnabled(EOutpostFeature::Respawn) && Start->GetChildActor()) Start->DestroyChildActor();
                    else if (Profile->IsFeatureEnabled(EOutpostFeature::Respawn) && !Start->GetChildActor()) Start->CreateChildActor();
                }
        }
    }
    if (auto* Elevator = Cast<AFGBuildableSpaceElevator>(GetOwner()))
    {
        const bool MergeMarker=IsDocked() && Profile->IsFeatureEnabled(EOutpostFeature::SharedDockMarker);
        if (MergeMarker && GetNetMode()!=NM_DedicatedServer)
            SuppressedMarker=Elevator->RemoveAsRepresentation() || SuppressedMarker;
        else if (SuppressedMarker && Elevator->AddAsRepresentation())
            SuppressedMarker=false;
        TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(Elevator);
        UFGFactoryConnectionComponent::SortComponentList(Ports);
        const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
        if (Ports.Num() == 6)
            for (int32 I = 0; I < 6; ++I)
            {
                const bool Enabled = Profile->IsInputEnabled(Anchors[I].Id);
                if (Enabled && !Ports[I]->IsRegistered()) Ports[I]->RegisterComponent();
                else if (!Enabled && Ports[I]->IsRegistered() && !Ports[I]->IsConnected() && !Ports[I]->GetConnection())
                    Ports[I]->UnregisterComponent();
            }
    }
}

void UOutpostCarrierComponent::ReleaseRiftDisplay()
{
    auto* OwnedDisplay = Display.Get();
    if (IsValid(OwnedDisplay) && OwnedDisplay->GetOwner() == GetOwner())
    {
        OwnedDisplay->SetActorHiddenInGame(true);
        OwnedDisplay->SetActorEnableCollision(false);
        OwnedDisplay->ReleaseRig();
        OwnedDisplay->Destroy();
    }
    Display = nullptr;
}

void UOutpostCarrierComponent::BeginDismantle()
{
    if (Removing) return;
    Removing = true;
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(SettlementTimer);
    if (Shell) Shell->Retire();
    if (GetOwner()) OutpostRetireLadders(*GetOwner());
    if (auto* Hub = Cast<AFGBuildableTradingPost>(GetOwner()); Hub && Hub->HasAuthority())
        AOutpostCampaignFoundation::UpdateCoveredHatchers(GetWorld());
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
    ReleaseRiftDisplay();
    // Retire local collision at the start of the dissolve, including the input banks.
    const auto Retire = [](UStaticMeshComponent* Part)
    {
        if (!IsValid(Part)) return;
        Part->SetHiddenInGame(true);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    };
    for (const auto& Part : PhysicalParts) Retire(Part.Get());
    for (const auto& Part : ModelParts) Retire(Part.Value);
}

void UOutpostCarrierComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    Unloading=Reason!=EEndPlayReason::Destroyed;
    BeginDismantle();
    Super::EndPlay(Reason);
}

static float CampaignTime(const UWorld* World)
{
    const auto* State=World->GetGameState();
    return State?State->GetServerWorldTimeSeconds():World->GetTimeSeconds();
}
bool UOutpostCampaignSite::ClaimBuildingRecipes(const UObject* Context,FName Provider,FBuildingProfileFactory MakeBuildingProfile)
{
    auto* World=Context?Context->GetWorld():nullptr;
    auto* State=World?World->GetSubsystem<UOutpostWorldSubsystem>():nullptr;
    const auto* Coordinator=World?World->GetSubsystem<UOutpostPlan>():nullptr;
    const auto* Plan=Coordinator?Coordinator->GetPlan():nullptr;
    if (!State || !Plan || Plan->Stamp.Campaign.IsNone() || Provider.IsNone() || !MakeBuildingProfile ||
        !Plan->Providers.Contains(Provider) ||
        !Plan->Definitions.ContainsByPredicate([&](const auto& Row){
            return Row.Target==TEXT("FactoryOutpost.Sites") && Row.Field==TEXT("CampaignRecipeProvider")
                && Row.Id.ToString().StartsWith(Provider.ToString()+TEXT(".")) && Plan->Reachable.Contains(Row.Id);
        }) || (!State->RecipeProvider.IsNone() && (State->RecipeProvider!=Provider ||
            State->CampaignBuildingProfile!=MakeBuildingProfile))) return false;
    auto* Registry=World->GetSubsystem<UOutpostProviderRegistry>();
    if (!Registry) return false;
    if (Registry->bClaim && State->RecipeProvider==Provider && State->CampaignBuildingProfile==MakeBuildingProfile) return true;
    FString Why;
    if (!Registry->StageClaim(Provider,MakeBuildingProfile(State),*Plan,Why)) return false;
    State->RecipeProvider=Provider;
    State->CampaignBuildingProfile=MakeBuildingProfile;
    return true;
}
void UOutpostCampaignSite::ReleaseBuildingRecipes(const UObject* Context,FName Provider)
{
    auto* World=Context?Context->GetWorld():nullptr;
    auto* State=World?World->GetSubsystem<UOutpostWorldSubsystem>():nullptr;
    if (!State || State->RecipeProvider!=Provider || !State->CampaignBuildingProfile) return;
    if (auto* Registry=World->GetSubsystem<UOutpostProviderRegistry>(); Registry && Registry->bClaim)
        Registry->Undo();
    State->RecipeProvider=NAME_None;
    State->CampaignBuildingProfile=nullptr;
}
FName UOutpostCampaignSite::GetRecipeProvider(const UObject* Context)
{
    auto* World=Context?Context->GetWorld():nullptr;
    const auto* State=World?World->GetSubsystem<UOutpostWorldSubsystem>():nullptr;
    return State?State->RecipeProvider:NAME_None;
}
UOutpostProfile* UOutpostCampaignSite::MakeCampaignBuildingProfile(UObject* Outer)
{
    auto* World=Outer?Outer->GetWorld():nullptr;
    const auto* State=World?World->GetSubsystem<UOutpostWorldSubsystem>():nullptr;
    if (const auto* D=UOutpostProviderLibrary::Active(Outer);D && D->Building)
        return DuplicateObject<UOutpostProfile>(D->Building,Outer);
    return State&&State->CampaignBuildingProfile?State->CampaignBuildingProfile(Outer):nullptr;
}
const TCHAR* UOutpostCampaignSite::DeckAsset(){ return TEXT("/FactoryOutpost/Works/SM_R10_Deck_94fa5c5b1.SM_R10_Deck_94fa5c5b1"); }
UOutpostCampaignSite::UOutpostCampaignSite(){ SetIsReplicatedByDefault(true); }
void UOutpostCampaignSite::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UOutpostCampaignSite,Stage);
    DOREPLIFETIME(UOutpostCampaignSite,Settlement);
    DOREPLIFETIME(UOutpostCampaignSite,PreviousStage);
    DOREPLIFETIME(UOutpostCampaignSite,MotionStart);
    DOREPLIFETIME(UOutpostCampaignSite,PulseStart);
    DOREPLIFETIME(UOutpostCampaignSite,RequestedClip);
}
void UOutpostCampaignSite::BeginPlay()
{
    Super::BeginPlay();
    auto* Building=GetOwner();
    if (Building->HasAuthority())
    {
        if (auto* State=AOutpostWorldState::Get(this)) State->DiscoveryPending=true;
        const float Now=CampaignTime(GetWorld());
        if (SavedMotionElapsed>=0.f && SavedMotionElapsed<StageDuration(Stage))
            MotionStart=Now-SavedMotionElapsed;
        if (SavedPulseElapsed>=0.f && SavedPulseElapsed<4.9f)
            PulseStart=Now-SavedPulseElapsed;
        if (SavedClip>=1 && SavedClip<=UOutpostLayoutLibrary::GetMotionStageCount() &&
            SavedClipElapsed>=0.f && SavedClipElapsed<StageDuration(SavedClip))
        {
            RequestedClip.Motion=SavedClip;
            RequestedClip.Start=Now-SavedClipElapsed;
        }
    }
    const FTransform Deck=FTransform(FVector(0,0,190))*Building->GetActorTransform();
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/FactoryOutpost/Works/M_OutpostPaint.M_OutpostPaint"));
    if (Material) Paint=UMaterialInstanceDynamic::Create(Material,this);
    AssembleDeck(Building,Deck,false,true,Parts,Paint);
    AssembleDeck(Building,Deck,true,false,Parts,Paint);
    Shell=MakeShared<FOutpostShell>();
    if (Building->HasAuthority() && Settlement.Installed>=0)
    {
        FString Reason;
        if (!FOutpostShell::Clear(*Building,Settlement.Installed,INDEX_NONE,Reason,true))
        {
            Settlement.Pending=Settlement.Installed;
            Settlement.Installed=INDEX_NONE;
            Settlement.Obstruction=Reason;
            ++Settlement.Revision;
            Building->ForceNetUpdate();
        }
    }
    // Combined sites have no standalone ship cradle.
    const auto Pads=UOutpostLayoutLibrary::GetWorkshopAnchors();
    const auto* State=AOutpostWorldState::Get(this);
    const auto* Definition=UOutpostProviderLibrary::Active(this);
    const auto* Profile=Definition&&Definition->Building?Definition->Building.Get():
        (State?State->GetBuildingProfile():nullptr);
    for (auto& Part:Parts)
    {
        if (Part->ComponentHasTag(TEXT("FactoryOutpost.ShipFoot")))
        {
            Part->SetVisibility(false);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        if (Profile) for (const auto& Pad:Pads)
            if (Part->ComponentHasTag(Pad.Id)) Part->SetVisibility(Profile->IsPadEnabled(Pad.Id));
    }
    if (GetNetMode()!=NM_DedicatedServer)
    {
        FActorSpawnParameters Spawn;
        Spawn.Owner=Building;
        Spawn.ObjectFlags|=RF_Transient;
        Display=GetWorld()->SpawnActor<AOutpostDisplay>(Spawn);
        if (Display && !Display->InitializeDisplay(Deck,Stage,false))
        {
            Display->Destroy();
            Display=nullptr;
        }
    }
    RefreshStage();
}
float UOutpostCampaignSite::StageDuration(int32 Stage)
{
    return Stage>=6?36.f:Stage>=4?26.f:18.f;
}
void UOutpostCampaignSite::SetInstallationStage(int32 NewStage,float StartSeconds)
{
    if (Retired || !GetOwner()->HasAuthority() || NewStage==Stage || !FMath::IsFinite(StartSeconds) ||
        NewStage<0 || NewStage>UOutpostLayoutLibrary::GetMotionStageCount()) return;
    GetOwner()->FlushNetDormancy();
    PreviousStage=Stage;
    RequestedClip=FOutpostRequestedClip{};
    MotionStart=NewStage==Stage+1 && StartSeconds>=0.f?StartSeconds:-BIG_NUMBER;
    Stage=NewStage;
    RefreshStage();
    GetOwner()->ForceNetUpdate();
}
void UOutpostCampaignSite::PulseRift(float StartSeconds)
{
    if (Retired || !GetOwner()->HasAuthority() || Stage<1 || StartSeconds<0.f) return;
    GetOwner()->FlushNetDormancy();
    PulseStart=StartSeconds;
    RefreshStage();
    GetOwner()->ForceNetUpdate();
}
bool UOutpostCampaignSite::PlayMotionClip(int32 Motion,float Elapsed)
{
    if (Retired || !GetOwner()->HasAuthority() || Stage<1 || Motion<1 ||
        Motion>UOutpostLayoutLibrary::GetMotionStageCount() || !FMath::IsFinite(Elapsed) ||
        Elapsed<0.f || Elapsed>=StageDuration(Motion) || HasMotionClip())
        return false;
    RequestedClip.Motion=Motion;
    RequestedClip.Start=CampaignTime(GetWorld())-Elapsed;
    GetOwner()->FlushNetDormancy();
    RefreshStage();
    GetOwner()->ForceNetUpdate();
    return true;
}
bool UOutpostCampaignSite::HasMotionClip() const
{
    return !Retired && RequestedClip.Motion>=1 &&
        CampaignTime(GetWorld())<RequestedClip.Start+StageDuration(RequestedClip.Motion);
}
float UOutpostCampaignSite::MotionClipElapsed() const
{
    return HasMotionClip()?FMath::Max(0.f,CampaignTime(GetWorld())-RequestedClip.Start):-1.f;
}
void UOutpostCampaignSite::CaptureAnimationForSave()
{
    const float Now=CampaignTime(GetWorld());
    SavedMotionElapsed=MotionStart>-BIG_NUMBER?FMath::Max(0.f,Now-MotionStart):-1.f;
    SavedPulseElapsed=PulseStart>-BIG_NUMBER?FMath::Max(0.f,Now-PulseStart):-1.f;
    SavedClip=HasMotionClip()?RequestedClip.Motion:0;
    SavedClipElapsed=SavedClip?MotionClipElapsed():0.f;
}
void UOutpostCampaignSite::RefreshStage()
{
    if (Retired || !Shell || !GetWorld() || GetWorld()->bIsTearingDown) return;
    auto& Timers=GetWorld()->GetTimerManager();
    if (GetOwner()->HasAuthority())
    {
        Timers.ClearTimer(SettlementTimer);
        float End=MotionStart>-BIG_NUMBER ? MotionStart+StageDuration(Stage) : -BIG_NUMBER;
        if (HasMotionClip()) End=FMath::Max(End,RequestedClip.Start+StageDuration(RequestedClip.Motion));
        const float Delay=End-CampaignTime(GetWorld());
        if (Delay>0.f)
        {
            if (Settlement.Installed==INDEX_NONE && Settlement.Pending==INDEX_NONE)
                OutpostSettle(*GetOwner(),Settlement,MotionStart>-BIG_NUMBER?PreviousStage:Stage);
            Timers.SetTimer(SettlementTimer,this,&UOutpostCampaignSite::RefreshStage,Delay+.01f,false);
        }
        else
        {
            OutpostSettle(*GetOwner(),Settlement,Stage);
            if (Settlement.Pending!=INDEX_NONE)
                Timers.SetTimer(SettlementTimer,this,&UOutpostCampaignSite::RefreshStage,2.f,false);
        }
    }
    Shell->Sync(*GetOwner(),Settlement);
    for (auto& Part:Parts)
        if (IsValid(Part) && Part->ComponentHasTag(TEXT("FactoryOutpost.Console")))
        {
            const bool Visible=Stage>0 && UOutpostProviderLibrary::Control(this,false)!=EOutpostControl::Disabled;
            Part->SetVisibility(Visible);
            Part->SetCollisionEnabled(Visible?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
        }
    if (!IsValid(Display)) return;
    if (HasMotionClip())
        Display->PlayServerVisualTransition(RequestedClip.Motion-1,RequestedClip.Motion,RequestedClip.Start,
            StageDuration(RequestedClip.Motion),Stage);
    else if (MotionStart>-BIG_NUMBER && Stage>0)
        Display->PlayServerVisualTransition(PreviousStage,Stage,MotionStart,StageDuration(Stage));
    else Display->SetSettledStage(Stage);
    if (PulseStart>-BIG_NUMBER && PulseStart+4.9f>CampaignTime(GetWorld())) Display->PlayPulse(PulseStart);
}
UMaterialInstanceDynamic* UOutpostCampaignSite::RigPaint() const
{
    return IsValid(Display)?Display->GetRigPaint():nullptr;
}
void UOutpostCampaignSite::PreviewMotion(int32 Step,float Fraction)
{
    if (!IsValid(Display) || Retired) return;
    Display->SetSettledStage(Step);
    const float Start=AOutpostDisplay::StageEnd(Step-1);
    Display->SetVisualTime(FMath::Lerp(Start,AOutpostDisplay::StageEnd(Step),FMath::Clamp(Fraction,0.f,1.f)));
}
void UOutpostCampaignSite::ResumeAnimation()
{
    RefreshStage();
}
void UOutpostCampaignSite::Pack()
{
    if (Retired) return;
    Retired=true;
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(SettlementTimer);
    if (Shell) Shell->Retire();
    if (GetOwner()) OutpostRetireLadders(*GetOwner());
    if (IsValid(Display) && Display->GetOwner()==GetOwner())
    {
        Display->SetActorHiddenInGame(true);
        Display->SetActorEnableCollision(false);
        Display->ReleaseRig();
        Display->Destroy();
    }
    Display=nullptr;
    for (auto& Part:Parts) if (IsValid(Part)) Part->DestroyComponent();
    Parts.Reset();
}
void UOutpostCampaignSite::EndPlay(const EEndPlayReason::Type Reason)
{
    Pack();
    Super::EndPlay(Reason);
}
