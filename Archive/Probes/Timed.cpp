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
