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
#include "Components/BoxComponent.h"
#include "OutpostWorldState.h"
#include "OutpostShell.h"
#include "Misc/FileHelper.h"
#include "FGGiftRainSpawner.h"
#include "FGCharacterPlayer.h"
#include "GameFramework/PlayerController.h"

#include "FGGamePhaseManager.h"
#include "FGGamePhase.h"
#include "FGFallingGiftBundle.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Camera/CameraActor.h"
#include "OutpostDeckGeometry.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
namespace OutpostSettlementExperiment
{
static void Pump(UWorld* W,ELevelTick,float)
{
    static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostQAGift")) &&
        FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostProbe")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NoSteam")) &&
        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()).Contains(TEXT("HWPlayQA/Profiles/gift")) &&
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
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("%.3f %s\n"),T,*Row),*(FPaths::ProjectSavedDir()/TEXT("FactoryOutpost/gifts.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
    };
    if(T>48.){ Next=1.e8; Record(TEXT("End of test")); FPlatformMisc::RequestExit(false); return; }
    if(T<10.)return;
    auto* State=AOutpostWorldState::Get(W);
    auto* Phase=AFGGamePhaseManager::Get(W);
    if(!State || !Phase)return;
    for(const auto& Site:State->GetSites())
    {
        auto* Rift=Site.Rift.Get();
        if(!Rift)continue;
        const auto& V=Site.Visual;
        const FTransform Deck=OutpostDeckFrame(*Rift);

        static TWeakObjectPtr<AFGFallingGiftBundle> Sample;
        static bool Spawned=false;
        if(!Spawned) {
            for(TActorIterator<AFGGiftRainSpawner> I(W);I;++I) {
                Sample=I->SpawnRandomGiftAtLocation(Deck.TransformPosition(FVector(100.,0.,1150.)));
                Record(TEXT("Spawner ")+I->GetName()+TEXT(" gift ")+GetNameSafe(Sample.Get()));
                if(Sample.IsValid()){Spawned=true;break;}
            }
        }
        auto* G=Sample.Get();
        if(!G) {if(T>15.) for(TActorIterator<AFGFallingGiftBundle> I(W);I;++I) {Sample=*I; G=Sample.Get(); Spawned=true;break;} if(!G)return;}
        auto Flag=[G](const TCHAR* N){auto* P=FindFProperty<FBoolProperty>(G->GetClass(),N);return P?int(P->GetPropertyValue_InContainer(G)):-1;};
        auto Reward=[G](){auto* P=FindFProperty<FIntProperty>(G->GetClass(),TEXT("mSelectedRandomRewardIndex"));return P?P->GetPropertyValue_InContainer(G):-1;};
        auto* PC=W->GetFirstPlayerController();
        auto* Player=PC?Cast<AFGCharacterPlayer>(PC->GetPawn()):nullptr;
        auto Report=[&](){
            FVector Centre,Half;G->GetActorBounds(true,Centre,Half);
            Record(FString::Printf(TEXT("%s %s offset %s half %s landed %d falling %d taken %d replicate %d move %d role %d reward %d pickup %d"),
                *G->GetName(),*Deck.InverseTransformPosition(G->GetActorLocation()).ToString(),*(Centre-G->GetActorLocation()).ToString(),*Half.ToString(),
                Flag(TEXT("mHasLanded")),Flag(TEXT("mIsFalling")),Flag(TEXT("mWasPickedUp")),G->GetIsReplicated(),G->IsReplicatingMovement(),int(G->GetLocalRole()),Reward(),Player?int(G->CanBePickedUp(Player)):-1));
            TInlineComponentArray<UPrimitiveComponent*> Components(G);
            for(auto* C:Components) Record(FString::Printf(TEXT("  %s root %d mobile %d query %d phys %d pawn %d type %d center %s half %s"),*C->GetName(),G->GetRootComponent()==C,int(C->Mobility),C->IsQueryCollisionEnabled(),C->IsSimulatingPhysics(),int(C->GetCollisionResponseToChannel(ECC_Pawn)),int(C->GetCollisionObjectType()),*(C->Bounds.Origin-G->GetActorLocation()).ToString(),*C->Bounds.BoxExtent.ToString()));
        };
        static double NextReport=0;
        if(T>NextReport){Report();NextReport=T+4.;}

        if(!Placed && T>23. && Flag(TEXT("mHasLanded"))==1) {
            Placed=true;
            G->SetActorLocation(Deck.TransformPosition(FVector(550.,-952.63,21000.)),false,nullptr,ETeleportType::TeleportPhysics);
            Report();
            FString R;const bool Ok=FOutpostShell::Clear(*Rift,8,1,R);
            Record(FString::Printf(TEXT("Preflight clear %d blocker %s"),Ok,*R));
        }

        break;
    }
}
static FDelegateHandle Handler=FWorldDelegates::OnWorldPostActorTick.AddStatic(&Pump);
}
