#include "OutpostDisplay.h"
#include "OutpostLayoutLibrary.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/GameStateBase.h"
DEFINE_LOG_CATEGORY_STATIC(LogOutpostRig, Log, All);
#include "OutpostRig.inl"
#include "OutpostShell.h"
#include "OutpostCampaignFoundation.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

bool AOutpostDisplay::HasRigSource()
{
    const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("FactoryOutpost"));
    if (!Plugin) return false;
    const TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*(Plugin->GetContentDir()/TEXT("Lance.bin"))));
    if (!Reader || Reader->TotalSize() < 4 * sizeof(int32)) return false;
    int32 Magic = 0, Rate = 0, Slots = 0, Count = 0;
    *Reader << Magic << Rate << Slots << Count;
    return !Reader->IsError() && Magic == 0x52494634 && Rate == 30 && Slots == 4767 && Count == 953;
}

void FOutpostRigDeleter::operator()(FLanceRuntime* Runtime) const { delete Runtime; }

AOutpostDisplay::AOutpostDisplay()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickInterval=1.f/30.f;
    bReplicates = false;
    Frame = CreateDefaultSubobject<USceneComponent>(TEXT("DeckFrame"));
    SetRootComponent(Frame);
}
AOutpostDisplay::~AOutpostDisplay() = default;

bool AOutpostDisplay::InitializeDisplay(const FTransform& DeckFrame, int32 SettledStage, bool IncludeDeck)
{
    if (!GetWorld() || GetWorld()->bIsTearingDown || Rig || GetNetMode() == NM_DedicatedServer || SettledStage < 0 || SettledStage > 8) return false;
    SetActorTransform(DeckFrame);
    PreparationStart=FPlatformTime::Seconds();
    Rig.Reset(new FLanceRuntime());
    if (!Rig->Prepared.IsValid()) { Rig.Reset(); return false; }
    Preparing=true;
    // The display owns the future. No callback can outlive a packed building.
    // A local, non-colliding silhouette shows a late joiner where the solid is.
    if (!Rig->Prepared.IsReady())
    {
        if (auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")))
        {
            LoadingShell=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
            AddInstanceComponent(LoadingShell);
            LoadingShell->SetupAttachment(Frame);
            LoadingShell->SetStaticMesh(Cube);
            LoadingShell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            LoadingShell->SetGenerateOverlapEvents(false);
            LoadingShell->SetCanEverAffectNavigation(false);
            LoadingShell->SetCastShadow(false);
            LoadingShell->RegisterComponent();
            for (const auto& Box:FOutpostShell::Geometry(SettledStage))
                LoadingShell->AddInstance(FTransform(FRotator(0,Box.Yaw,0),Box.Centre,Box.Half/50.));
        }
    }
    SetActorTickEnabled(true);
    struct FPart { const TCHAR* Mesh; int32 Kind, Index; double X,Y,Z,QX,QY,QZ,QW,SX,SY,SZ; };
    static const FPart Parts[] = {
        #include "OutpostDeck.inl"
    };
    auto* Paint = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/FactoryOutpost/Works/M_OutpostPaint.M_OutpostPaint"));
    for (const auto& Part : Parts)
    {
        // The procedural rig owns the shutters. Only twelve physical bays are active.
        if (Part.Kind == 8 || (Part.Kind == 4 && Part.Index >= 12)
            || !IncludeDeck) continue;
        // The receiver console needs the same authored-yaw correction as the baseline.
        const bool Console = FString(Part.Mesh).Contains(TEXT("_Console_"));
        auto* Mesh = LoadObject<UStaticMesh>(nullptr,
            *FString::Printf(TEXT("/FactoryOutpost/Works/%s.%s"), Part.Mesh, Part.Mesh));
        if (!Mesh) { UE_LOG(LogOutpostRig, Error, TEXT("Missing rigid fitting %s"), Part.Mesh); continue; }
        auto* Component = NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(Component);
        Component->SetupAttachment(Frame);
        Component->SetStaticMesh(Mesh);
        const FQuat Rotation(Part.QX, Part.QY, Part.QZ, Part.QW);
        FTransform Pose(
            Console ? FQuat(FVector::UpVector, PI) * Rotation : Rotation,
            FVector(Part.X, Part.Y, Part.Z), FVector(Part.SX, Part.SY, Part.SZ));
        if (Part.Kind == 1 || Part.Kind == 2)
        {
            const FVector Anchor = DeckFrame.TransformPosition(FVector(Part.X, Part.Y, 0.));
            FHitResult Hit;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(OutpostVisualFeet), false, this);
            if (GetWorld()->LineTraceSingleByChannel(Hit, Anchor + FVector(0,0,12.),
                Anchor - FVector(0,0,50000.), ECC_Visibility, Query))
            {
                const double Heel = Hit.ImpactPoint.Z - Anchor.Z - 6.;
                if (Part.Kind == 2) Pose.SetLocation(FVector(Part.X, Part.Y, Heel));
                else Pose.SetScale3D(FVector(Part.SX, Part.SY, FMath::Max(.015, (-58.-Heel)/100.)));
            }
        }
        Component->SetRelativeTransform(Pose);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCanEverAffectNavigation(false);
        if (Paint) Component->SetMaterial(0, Paint);
        if (Part.Kind == 0 || Part.Kind == 2) Component->SetCustomPrimitiveDataFloat(20, 1.f);
        if (Console && SettledStage == 0) Component->SetVisibility(false);
        Component->RegisterComponent();
    }
    SetVisualTime(FLanceRuntime::PilotEnd(SettledStage));
    return true;
}

bool AOutpostDisplay::FinishPreparation()
{
    if (!Preparing) return true;
    if (!Rig->Prepared.IsReady()) return false;
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_RegisterPrepared);
    const double Started=FPlatformTime::Seconds();
    auto* Artifact=LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/FactoryGame/World/Benefit/AlienArtifact/Mesh/AlienArtifact_03_static.AlienArtifact_03_static"));
    if (!Artifact) UE_LOG(LogOutpostRig,Warning,TEXT("Rift reflector asset missing."));
    Preparing=false;
    if (!Rig->Load(Frame,Artifact))
    {
        UE_LOG(LogOutpostRig,Error,TEXT("Rift decode or registration failed. Keeping the safe loading silhouette."));
        SetActorTickEnabled(false);
        Rig.Reset();
        return false;
    }
    // Only the base carries the deep actuator and final beam. Late banks
    // keep their authored bounds, geometry and visibility thresholds.
    Rig->Skin->SetBoundsScale(1.03f);
    if (const auto* Building=Cast<AFGBuildable>(GetOwner()))
        AOutpostCampaignFoundation::ApplyEnamel(Rig->Paint,Building->GetCustomizationData_Native());
    // A moving display is evaluated against current server time in Tick
    // below, without uploading the obsolete pose captured during the wait.
    if (!ServerClocked && MotionFrom+MotionElapsed>=MotionTo) SetVisualTime(PendingSeconds);
    if (LoadingShell) { LoadingShell->DestroyComponent(); LoadingShell=nullptr; }
    UE_LOG(LogOutpostRig,Display,TEXT("Outpost asynchronous read+decode %.1f ms, registration %.1f ms"),
        1000.*(Started-PreparationStart),1000.*(FPlatformTime::Seconds()-Started));
    return true;
}

void AOutpostDisplay::SetVisualTime(float Seconds)
{
    PendingSeconds=FMath::Clamp(Seconds,0.f,StageEnd(8));
    if (!Rig || Preparing || PendingSeconds==Rig->LastSeconds) return;
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_PoseAndUpload);
    if (FMath::Abs(PendingSeconds-Rig->LastSeconds)>2.f)
    {
        TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_Seek);
        // Same last-key-at-or-before rule as sequential playback.
        for (auto& Track:Rig->Bodies)
        {
            int32 A=0,B=Track.Keys.Num();
            while (A+1<B)
            {
                const int32 Mid=(A+B)/2;
                if (Track.Keys[Mid].Frame<=PendingSeconds*Rig->Rate) A=Mid;
                else B=Mid;
            }
            Track.Index=A;
        }
    }
    // Move the one-time proxy allocation into the hidden interval. Never
    // register collision or advance animation while warming a bank.
    if (ServerClocked && MotionTo>PendingSeconds)
        for (int32 I=0;I<3;++I)
        {
            const float Threshold=StageEnd(I+5)+4.f;
            if (Rig->Banks[I] || MotionTo<=Threshold || PendingSeconds<Threshold-3.f || PendingSeconds>Threshold) continue;
            TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_PrewarmBank);
            Rig->Stowed[I].bSectionVisible=false;
            Rig->Banks[I]=Rig->RegisterLayer(Rig->Skin,Rig->Stowed[I]);
            break;
        }
    const bool Beam=PendingSeconds>=240.f;
    if (Beam!=(Rig->LastSeconds>=240.f)) Rig->Skin->SetBoundsScale(Beam?4.85f:1.03f);
    Rig->Apply(PendingSeconds);
}

void AOutpostDisplay::SetSettledStage(int32 Stage)
{
    ServerClocked=false;
    ServerReturnStage=INDEX_NONE;
    MotionFrom=MotionTo=FLanceRuntime::PilotEnd(Stage);
    SetActorTickEnabled(Preparing || PulseStart>-BIG_NUMBER);
    SetVisualTime(FLanceRuntime::PilotEnd(Stage));
}

void AOutpostDisplay::PlayVisualTransition(int32 FromStage,int32 ToStage,float ElapsedSeconds)
{
    ServerClocked=false;
    ServerReturnStage=INDEX_NONE;
    MotionFrom=FLanceRuntime::PilotEnd(FromStage); MotionTo=FLanceRuntime::PilotEnd(ToStage);
    MotionElapsed=FMath::Clamp(ElapsedSeconds,0.f,FMath::Max(0.f,MotionTo-MotionFrom));
    SetVisualTime(MotionFrom+MotionElapsed);
    SetActorTickEnabled(Preparing || MotionFrom+MotionElapsed<MotionTo);
}

void AOutpostDisplay::PlayServerVisualTransition(int32 FromStage,int32 ToStage,float StartServerSeconds,float Duration,
    int32 ReturnStage)
{
    const float From=FLanceRuntime::PilotEnd(FromStage);
    const float To=FLanceRuntime::PilotEnd(ToStage);
    Duration=Duration>0.f?Duration:FMath::Abs(To-From);
    if (ServerClocked && MotionFrom==From && MotionTo==To && ServerStartSeconds==StartServerSeconds &&
        ServerDuration==Duration && ServerReturnStage==ReturnStage) return;
    ServerClocked=true; MotionFrom=From; MotionTo=To; ServerStartSeconds=StartServerSeconds;
    ServerDuration=Duration;
    ServerReturnStage=ReturnStage;
    const auto* State=GetWorld()->GetGameState();
    const float Now=State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    MotionElapsed=FMath::Clamp(Now-ServerStartSeconds,0.f,ServerDuration);
    if (MotionElapsed>=ServerDuration && ServerReturnStage!=INDEX_NONE)
    {
        SetSettledStage(ServerReturnStage);
        return;
    }
    SetVisualTime(FMath::Lerp(From,To,ServerDuration>0.f?MotionElapsed/ServerDuration:1.f));
    SetActorTickEnabled(Preparing || MotionElapsed<ServerDuration || PulseStart>-BIG_NUMBER);
}

void AOutpostDisplay::PlayPulse(float StartServerSeconds)
{
    if (!Rig || StartServerSeconds<=-BIG_NUMBER || PulseStart==StartServerSeconds) return;
    PulseStart=StartServerSeconds;
    SetActorTickEnabled(true);
}

void AOutpostDisplay::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Rig || !GetWorld() || GetWorld()->bIsTearingDown) return;
    const auto* State=GetWorld()->GetGameState();
    const float Now=State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    if (!FinishPreparation()) return;
    bool Moving=false;
    if (ServerClocked)
    {
        MotionElapsed=FMath::Clamp(Now-ServerStartSeconds,0.f,ServerDuration);
        SetVisualTime(FMath::Lerp(MotionFrom,MotionTo,ServerDuration>0.f?MotionElapsed/ServerDuration:1.f));
        Moving=MotionElapsed<ServerDuration;
        if (!Moving && ServerReturnStage!=INDEX_NONE) SetSettledStage(ServerReturnStage);
    }
    else if (MotionFrom+MotionElapsed<MotionTo)
    {
        MotionElapsed+=DeltaSeconds;
        SetVisualTime(FMath::Min(MotionTo,MotionFrom+MotionElapsed));
        Moving=MotionFrom+MotionElapsed<MotionTo;
    }
    if (PulseStart>-BIG_NUMBER && Rig && Rig->Paint)
    {
        const float Age=Now-PulseStart;
        const float Energy=FLanceRuntime::PilotEase(Age,0.f,2.84f)*(1.f-FLanceRuntime::PilotEase(Age,3.f,4.9f));
        Rig->Paint->SetScalarParameterValue(TEXT("Energy"),2.f*Energy);
        if (Age>=4.9f) PulseStart=-BIG_NUMBER;
    }
    SetActorTickEnabled(Moving || PulseStart>-BIG_NUMBER);
}

float AOutpostDisplay::StageEnd(int32 Stage) { return FLanceRuntime::PilotEnd(Stage); }
UMaterialInstanceDynamic* AOutpostDisplay::GetRigPaint() const { return Rig ? Rig->Paint : nullptr; }

void AOutpostDisplay::ReleaseRig()
{
    SetActorTickEnabled(false);
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
    Preparing=false;
    if (LoadingShell) { LoadingShell->DestroyComponent(); LoadingShell=nullptr; }
    if (Rig) Rig->ReleaseDisplay();
    Rig.Reset();
}

void AOutpostDisplay::EndPlay(const EEndPlayReason::Type Reason)
{
    ReleaseRig();
    Super::EndPlay(Reason);
}
