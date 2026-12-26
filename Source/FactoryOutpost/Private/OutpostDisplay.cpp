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
    auto Candidate = MakeUnique<FLanceRuntime>();
    auto* Artifact = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/FactoryGame/World/Benefit/AlienArtifact/Mesh/AlienArtifact_03_static.AlienArtifact_03_static"));
    if (!Candidate->Load(Frame, Artifact)) return false;
    Rig.Reset(Candidate.Release());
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

void AOutpostDisplay::SetVisualTime(float Seconds)
{
    if (Rig) Rig->Apply(FMath::Clamp(Seconds, 0.f, UOutpostLayoutLibrary::GetMotionEnd(UOutpostLayoutLibrary::GetMotionStageCount())));
}

void AOutpostDisplay::SetSettledStage(int32 Stage)
{
    ServerClocked=false;
    ServerReturnStage=INDEX_NONE;
    MotionFrom=MotionTo=FLanceRuntime::PilotEnd(Stage);
    SetActorTickEnabled(PulseStart>-BIG_NUMBER);
    SetVisualTime(FLanceRuntime::PilotEnd(Stage));
}

void AOutpostDisplay::PlayVisualTransition(int32 FromStage,int32 ToStage,float ElapsedSeconds)
{
    ServerClocked=false;
    ServerReturnStage=INDEX_NONE;
    MotionFrom=FLanceRuntime::PilotEnd(FromStage); MotionTo=FLanceRuntime::PilotEnd(ToStage);
    MotionElapsed=FMath::Clamp(ElapsedSeconds,0.f,FMath::Max(0.f,MotionTo-MotionFrom));
    SetVisualTime(MotionFrom+MotionElapsed);
    SetActorTickEnabled(MotionFrom+MotionElapsed<MotionTo);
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
    SetActorTickEnabled(MotionElapsed<ServerDuration || PulseStart>-BIG_NUMBER);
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
    if (Rig) Rig->ReleaseDisplay();
    Rig.Reset();
}

void AOutpostDisplay::EndPlay(const EEndPlayReason::Type Reason)
{
    ReleaseRig();
    Super::EndPlay(Reason);
}
