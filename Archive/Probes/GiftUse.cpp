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
#include "FGSaveSession.h"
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
    const bool Reload=FParse::Param(FCommandLine::Get(),TEXT("QAGiftReload"));
    const bool Full=!Reload;
    if(T>(Full?94.:38.)){ Next=1.e8; Record(TEXT("End of test")); FPlatformMisc::RequestExit(false); return; }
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
        const FVector SpawnLocation=Deck.TransformPosition(FVector(180.,0.,1150.));
        if(!Reload && !Spawned) for(TActorIterator<AFGGiftRainSpawner> I(W);I;++I) {
            Spawned=true;
            Sample=I->SpawnRandomGiftAtLocation(SpawnLocation);
            I->SpawnRandomGiftAtLocation(Deck.TransformPosition(FVector(-180.,0.,1150.)));
            Record(TEXT("Spawner ")+I->GetName()+TEXT(" result ")+GetNameSafe(Sample.Get()));
            break;
        }
        if(!Sample.IsValid()) for(TActorIterator<AFGFallingGiftBundle> I(W);I;++I){
            const double R=FVector::Dist2D(I->GetActorLocation(),Deck.GetLocation());
            if(Reload && R>=2247. && R<=4453. && FMath::Min(FMath::Min(FMath::Abs(R-2250.),FMath::Abs(R-2750.)),FMath::Min(FMath::Abs(R-3550.),FMath::Abs(R-4450.)))<1.) { Sample=*I;break; }
            if(!Reload && FVector::Dist2D(I->GetActorLocation(),SpawnLocation)<5.) {Sample=*I;break;}
        }
        auto* G=Sample.Get();
        if(!G) { if(T>24. && T<24.3) Record(TEXT("No native gift near centre")); return; }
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
        if(T>NextReport){Report();NextReport=T+(Full && T>29. && T<232.?30.:4.);;}

        if(T>29. && !PhaseSet && !Reload){
            PhaseSet=true;
            auto* P=LoadObject<UFGGamePhase>(nullptr,TEXT("/Game/FactoryGame/GamePhases/GP_Project_Assembly_Phase_1.GP_Project_Assembly_Phase_1"));
            Record(P && Phase->UpdateCurrentGamePhase(P,true)?TEXT("Set native phase 1"):TEXT("Phase selection failed"));
        }
        const FString Key=FString::Printf(TEXT("from %d target %d installed %d pending %d rev %d blocker %s"),V.FromStage,V.ToStage,V.Settlement.Installed,V.Settlement.Pending,int32(V.Settlement.Revision),*V.Settlement.Obstruction);
        if(Key!=Last){Record(Key); Last=Key; Report();}
        if(!Placed && T>26. && Player){
            Placed=true;
            const FVector P=G->GetActorLocation();
            const FVector Original=Player->GetActorLocation(); const FRotator OriginalRotation=Player->GetActorRotation();
            const bool OnTop=Player->TeleportTo(P+FVector(0.,0.,246.),OriginalRotation,false,false);
            FString Reason;
            const bool Pass=OnTop && FOutpostShell::Clear(*Rift,8,1,Reason,true);
            Record(FString::Printf(TEXT("Rider player onTop %d clear %d moved %d reason %s"),OnTop,Pass,!G->GetActorLocation().Equals(P,.1),*Reason));
            if(OnTop)Player->TeleportTo(Original,OriginalRotation,false,true);
        }
        if(T>80. && !Final && Player) {
            for(TActorIterator<AFGFallingGiftBundle> It(W);It;++It) if(FVector::Dist2D(It->GetActorLocation(),Deck.GetLocation())<4800.) Record(TEXT("Nearby bundle ")+It->GetName()+TEXT(" ")+Deck.InverseTransformPosition(It->GetActorLocation()).ToString());

            Final=true;Report();
            auto* Prim=G->FindComponentByClass<UStaticMeshComponent>();
            const FVector P=G->GetActorLocation();
            for(int I=0;I<8;++I) {
                const FVector D=FRotator(0.,45.*I,0.).Vector();
                if(Player->TeleportTo(P+D*214.+FVector(0.,0.,118.),(-D).Rotation(),false,false))break;
            }
            FUseState S;
            S.UseLocation=P+FVector(0.,0.,80.);
            IFGUseableInterface::Execute_UpdateUseState(G,Player,S.UseLocation,Prim,S);
            const bool Valid=UFGUseState::CanUseInState(S.GetState());
            Record(FString::Printf(TEXT("Native use state %s valid %d range %.2f"),*GetNameSafe(S.GetState().Get()),Valid,FVector::Dist(Player->GetActorLocation(),P)));
            if(Valid && FVector::Dist(Player->GetActorLocation(),P)<350.) {
                IFGUseableInterface::Execute_OnUse(G,Player,S);
                Record(FString::Printf(TEXT("After use valid %d taken %d"),IsValid(G),IsValid(G)?Flag(TEXT("mWasPickedUp")):-1));
            }
        }
        break;
    }
}
static FDelegateHandle Handler=FWorldDelegates::OnWorldPostActorTick.AddStatic(&Pump);
}
