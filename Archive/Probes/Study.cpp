#include "CoreMinimal.h"
#include "FGGameUserSettings.h"
#include "Patching/NativeHookManager.h"
#include "Misc/CoreDelegates.h"
namespace OutpostDesktopFixture
{
void Setup()
{
    static bool Started=false;
    if(Started)return;
    Started=true;
    if(!FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("HWPlayQA/Diagnostic/")) ||
       !FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostProbe")) ||
       !FParse::Param(FCommandLine::Get(),TEXT("NoSteam")) ||
       !FParse::Param(FCommandLine::Get(),TEXT("NoSound")))return;
    SUBSCRIBE_METHOD(UFGGameUserSettings::IsRunningOnSteamDeckOrConsole,[](auto& Scope) {
        static bool First=true;
        if(First){First=false;UE_LOG(LogTemp,Display,TEXT("Outpost QA: hardware type desktop supplied for user settings."));}
        Scope.Override(false);
    });
    UE_LOG(LogTemp,Display,TEXT("Outpost QA: desktop hardware fixture ready."));
}
static FDelegateHandle Handle=FCoreDelegates::OnBeginFrame.AddStatic(&Setup);
}
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "FGLadderComponent.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "OutpostCarrierComponent.h"
#include "OutpostWorldState.h"
#include "Misc/FileHelper.h"
namespace OutpostDiagnostics
{
struct Row { double T,Delta; float Game,Render,Gpu; int32 Pose,Pending,Rev,Motion,Target; };
static TArray<Row> Rows;
static FString Landings;
static void Write()
{
    if(Rows.IsEmpty())return;
    FString Out=TEXT("worldTime,frameMs,gameMs,renderMs,gpuMs,pose,pending,revision,from,to\n");
    Out.Reserve(Rows.Num()*84);
    for (const auto& R:Rows)
        Out+=FString::Printf(TEXT("%.5f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%d\n"),R.T,R.Delta,R.Game,R.Render,R.Gpu,R.Pose,R.Pending,R.Rev,R.Motion,R.Target);
    FFileHelper::SaveStringToFile(Out,*(FPaths::ProjectSavedDir()/TEXT("FactoryOutpost/timing.csv")));
    if(!Landings.IsEmpty())FFileHelper::SaveStringToFile(Landings,*(FPaths::ProjectSavedDir()/TEXT("FactoryOutpost/entrances.txt")));
}
static void Observe(UWorld* W,ELevelTick,float)
{
    if(!W || !W->IsGameWorld())return;
    static TWeakObjectPtr<UWorld> Active;
    static bool Capture=false;
    static double Previous=0.;
    static TWeakObjectPtr<AOutpostWorldState> Current;
    static double Next=0.;
    if(Active.Get()!=W){
        Active=W; Capture=W->GetName().Contains(TEXT("Persistent_Level")) && FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("HWPlayQA/Diagnostic/")) && FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostProbe"));
        if(Capture && Rows.IsEmpty()){Rows.Reserve(55000);FCoreDelegates::OnPreExit.AddStatic(&Write);
        FWorldDelegates::OnWorldCleanup.AddLambda([](UWorld* Clean,bool,bool){if(Clean==Active.Get())Write();});}
    }
    if (!Capture || Rows.Num()>=55000)return;
    double Time=FPlatformTime::Seconds();
    Row R{W->GetTimeSeconds(),Previous>0?(Time-Previous)*1000.:0.,float(FPlatformTime::ToMilliseconds(GGameThreadTime)),float(FPlatformTime::ToMilliseconds(GRenderThreadTime)),float(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())),-1,-1,-1,-1,-1};
    Previous=Time;
    static double NextObservation=0.;
    if(!Rows.IsEmpty() && Time<NextObservation) {
        R.Pose=Rows.Last().Pose; R.Pending=Rows.Last().Pending; R.Rev=Rows.Last().Rev; R.Motion=Rows.Last().Motion; R.Target=Rows.Last().Target;
    } else {
    NextObservation=Time+.10;
    if(!Current.IsValid()) Current=AOutpostWorldState::Get(W);
    if(Current.IsValid())for(const auto& Site:Current->GetSites())if(Site.Rift)
    {
        const auto& V=Site.Visual;
        R.Pose=V.Settlement.Installed; R.Pending=V.Settlement.Pending; R.Rev=V.Settlement.Revision; R.Motion=V.FromStage; R.Target=V.ToStage; break;
    }
    }
    Rows.Add(R);
    if(Landings.IsEmpty() && R.T>Next)
    {
        Next=R.T+3;
        for(TActorIterator<AFGBuildableTradingPost> It(W);It;++It)
        {
            auto* Carrier=It->FindComponentByClass<UOutpostCarrierComponent>();
            if(!Carrier || !Carrier->IsModelReady()) continue;
            const auto D=Carrier->GetDeckFrame();
            TInlineComponentArray<UFGLadderComponent*> Ladders(*It);
            for(auto* L:Ladders)
            {
                if(!L->ComponentHasTag(TEXT("FactoryOutpost.Entrance")))continue;
                const FVector Position=L->GetComponentLocation();
                const FVector Ext=L->GetScaledBoxExtent();
                const FVector Bottom=Position-FVector(0,0,Ext.Z);
                FHitResult Hit;
                const bool Ground=W->LineTraceSingleByChannel(Hit,Position+FVector(0,0,1000),Position-FVector(0,0,3000),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(OutpostQaProbe),false,*It));
                Landings+=FString::Printf(TEXT("Deck space %s extent %s, climb %s, registered %d, query %d, overlap events %d, pawn response %d, found ground %d, bottom minus ground at volume centre %.2f cm\n"),*D.InverseTransformPosition(Position).ToString(),*Ext.ToString(),*L->mClimbDirection.ToString(),L->IsRegistered(),L->IsQueryCollisionEnabled(),L->GetGenerateOverlapEvents(),int32(L->GetCollisionResponseToChannel(ECC_Pawn)),Ground,Bottom.Z-Hit.ImpactPoint.Z);
            }
        }
    }
}
static FDelegateHandle Observer=FWorldDelegates::OnWorldPostActorTick.AddStatic(&Observe);
}

#include "FGGamePhaseManager.h"
#include "FGGamePhase.h"
#include "FGFallingGiftBundle.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Camera/CameraActor.h"
#include "OutpostDeckGeometry.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"

#include "OutpostLayoutLibrary.h"
#include "Components/SceneComponent.h"
namespace TerrainStudy
{
static void Sample(UWorld* W,FVector Origin)
{
    AActor* A=W->SpawnActor<AActor>();
    if(!A)return;
    auto* R=NewObject<USceneComponent>(A,NAME_None,RF_Transient);
    A->AddInstanceComponent(R); A->SetRootComponent(R); R->SetMobility(EComponentMobility::Movable); R->RegisterComponent();
    FString Results=TEXT("x,y,z,yaw,edgeDepth,outerGround,fit,recheck,raise,timeMs\n");
    auto Hit=[W,A](FVector P,double& Elev)
    {
        FHitResult H;
        if(!W->LineTraceSingleByChannel(H,P+FVector(0,0,20000.),P-FVector(0,0,20000.),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(QADuneFit),false,A)))return false;
        if(!H.GetComponent() || H.GetComponent()->Mobility!=EComponentMobility::Static || Cast<AFGBuildable>(H.GetActor()))return false;
        Elev=H.ImpactPoint.Z; return true;
    };
    for(double X:{-24000.,-12000.,0.,12000.,24000.}) for(double Y:{-24000.,-12000.,0.,12000.,24000.})
    {
        if(X==0 && Y==0)continue;
        FVector P=Origin+FVector(X,Y,0);
        double Z=0;
        if(!Hit(P,Z))continue;
        P.Z=Z;
        for(double Yaw:{0.,45.,90.,180.,277.})
        {
            const FRotator Rot(0,Yaw,0);
            if(!A->SetActorLocationAndRotation(P,Rot))continue;
            double Front=0.,Rear=0.;
            const bool Edges=Hit(P+Rot.RotateVector(FVector(2986.,0,0)),Front) && Hit(P+Rot.RotateVector(FVector(-3958.,0,0)),Rear);
            const double Begin=FPlatformTime::Seconds();
            const bool Fit=UOutpostLayoutLibrary::FitPlatformToTerrain(*A,nullptr,true);
            const double Elapsed=(FPlatformTime::Seconds()-Begin)*1000;
            const bool Recheck=Fit && UOutpostLayoutLibrary::FitPlatformToTerrain(*A,nullptr,false);
            Results+=FString::Printf(TEXT("%.2f,%.2f,%.2f,%.0f,%.2f,%d,%d,%d,%.2f,%.4f\n"),P.X,P.Y,Z,Yaw,Edges?FMath::Abs(Front-Rear):-1.,Edges,Fit,Recheck,A->GetActorLocation().Z-Z,Elapsed);
        }
    }
    A->Destroy();
    FFileHelper::SaveStringToFile(Results,*(FPaths::ProjectSavedDir()/TEXT("terrain.csv")));
}
}

namespace OutpostSettlementExperiment
{
static void Pump(UWorld* W,ELevelTick,float)
{
    static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostQASettle")) &&
        FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostProbe")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NoSteam")) &&
        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()).Contains(TEXT("HWPlayQA/Profiles/settle")) &&
        FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("HWPlayQA/Diagnostic/"));
    if(!Enabled || !W || !W->IsGameWorld() || W->GetNetMode()!=NM_Standalone)return;
    static double Next=0.;
    const double T=W->GetTimeSeconds();
    if(T<Next || !W->GetName().Contains(TEXT("Persistent_Level")))return;
    Next=T+.25;
    static TWeakObjectPtr<AActor> Test;
    static TWeakObjectPtr<ACameraActor> Eye;
    static bool PhaseSet=false,Placed=false,Removed=false,Early=false,Final=false;
    static FString Last;
    auto Record=[T](const FString& Row) {
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("%.3f %s\n"),T,*Row),*(FPaths::ProjectSavedDir()/TEXT("qa-experiment.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
    };
    if(T>277.){ Next=1.e8; Record(TEXT("End of test")); FPlatformMisc::RequestExit(false); return; }
    if(T<5.)return;
    auto* State=AOutpostWorldState::Get(W);
    auto* Phase=AFGGamePhaseManager::Get(W);
    if(!State || !Phase)return;
    for(const auto& Site:State->GetSites())
    {
        auto* Rift=Site.Rift.Get();
        if(!Rift)continue;
        const auto& V=Site.Visual;
        const FTransform Deck=OutpostDeckFrame(*Rift);
        static bool Swept=false;
        if(!Swept && T>18.){ Swept=true; TerrainStudy::Sample(W,Rift->GetActorLocation()-FVector(15000.,0,0)); }
        if(!Eye.IsValid() && W->GetFirstPlayerController()) {
            const FVector Aim=Deck.TransformPosition(FVector(0,0,9750.));
            const FVector From=Deck.TransformPosition(FVector(21100.,-24500.,15790.));
            Eye=W->SpawnActor<ACameraActor>(From,(Aim-From).Rotation());
            if(Eye.IsValid()) W->GetFirstPlayerController()->SetViewTarget(Eye.Get());
        }
        if(!Early && T>9.){ Early=true; FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("early.png"),false,false); }
        if(!PhaseSet && T>12.) {
            auto* P=LoadObject<UFGGamePhase>(nullptr,TEXT("/Game/FactoryGame/GamePhases/GP_Project_Assembly_Phase_5.GP_Project_Assembly_Phase_5"));
            PhaseSet=true;
            Record(P && Phase->UpdateCurrentGamePhase(P,true)?TEXT("Set native phase 5 for isolated motion test"):TEXT("Phase selection failed"));
        }
        const FString Key=FString::Printf(TEXT("from %d target %d installed %d pending %d rev %d blocker %s"),V.FromStage,V.ToStage,V.Settlement.Installed,V.Settlement.Pending,int32(V.Settlement.Revision),*V.Settlement.Obstruction);
        if(Key!=Last){Record(Key); Last=Key;}
        if(!Placed && T>220.) {
            Placed=true;
            AActor* Actor=W->SpawnActor<AActor>();
            if(!Actor)return;
            Test=Actor;
            UBoxComponent* Box=NewObject<UBoxComponent>(Actor,NAME_None,RF_Transient);
            Actor->AddInstanceComponent(Box);Actor->SetRootComponent(Box);
            Box->SetMobility(EComponentMobility::Movable);Box->SetBoxExtent(FVector(40.));
            Box->SetWorldLocation(Deck.TransformPosition(FVector(550.,-952.63,21000.)));
            Box->SetCollisionProfileName(TEXT("BlockAllDynamic")); Box->SetCollisionObjectType(ECC_Vehicle);
            Box->SetGenerateOverlapEvents(false); Box->RegisterComponent();
            Record(TEXT("Vehicle-channel box placed at final fin: ")+Actor->GetName());
        }
        if(!Removed && T>248. && Test.IsValid()) {Removed=true; Test->Destroy(); Record(TEXT("Removed QA box")); }
        if(V.Settlement.Pending==8 && !V.Settlement.Obstruction.IsEmpty() && T>243.) {
            for(TActorIterator<AFGFallingGiftBundle> It(W);It;++It)
                if(It->GetName()==V.Settlement.Obstruction) {
                    if(It->SetActorLocation(Deck.TransformPosition(FVector(6900.,6000.,300.)),false,nullptr,ETeleportType::TeleportPhysics))
                        Record(TEXT("Moved obstructing seasonal pickup clear in QA clone: ")+It->GetName());
                }
        }
        if(!Final && T>260.) {Final=true; FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("settled.png"),false,false);}
        break;
    }
}
static FDelegateHandle Handler=FWorldDelegates::OnWorldPostActorTick.AddStatic(&Pump);
}
