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
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "FGCharacterPlayer.h"
#include "FGCharacterMovementComponent.h"
#include "Misc/FileHelper.h"
#include "Components/CapsuleComponent.h"
#include "FGLadderComponent.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "OutpostCarrierComponent.h"
namespace QaWalk
{
void Tick(UWorld* W,ELevelTick,float)
{
    static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostQAWalk")) &&
        FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostProbe")) && FParse::Param(FCommandLine::Get(),TEXT("NoSteam")) &&
        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()).Contains(TEXT("HWPlayQA/Profiles/walk")) &&
        FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("HWPlayQA/Diagnostic/"));
    if(!Enabled || !W || W->GetNetMode()!=NM_Standalone || !W->IsGameWorld())return;
    const double T=W->GetTimeSeconds();
    if(T<8.)return;
    auto* C=W->GetFirstPlayerController();
    auto* P=C?Cast<AFGCharacterPlayer>(C->GetPawn()):nullptr;
    auto* M=P?Cast<UFGCharacterMovementComponent>(P->GetCharacterMovement()):nullptr;
    if(!M)return;
    static int Last=-1;
    static TWeakObjectPtr<UFGLadderComponent> Ladder;
    static FTransform Deck;
    static FVector Dir;
    static FString Rows=TEXT("time,pass,x,y,footZ,vz,ground,onLadder,overlap,inputBlocked,reverse\n");
    static double Start=0.;
    static bool Reverse=false;
    const int Pass=int((T-8.)/8.);
    if(Pass!=Last){
        if(Last>=0) FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/TEXT("climb.csv")));
        if(Pass>=4){FPlatformMisc::RequestExit(false);return;}
        Last=Pass; Reverse=false; Ladder.Reset();
        if(M->IsClimbingOnLadder())M->StopClimbLadder();
        for(TActorIterator<AFGBuildableTradingPost> It(W);It;++It){
            auto* Hub=It->FindComponentByClass<UOutpostCarrierComponent>();
            if(!Hub)continue;
            Deck=Hub->GetDeckFrame();
            TInlineComponentArray<UFGLadderComponent*> Ladders(*It);
            for(auto* L:Ladders){
                if(!L->ComponentHasTag(TEXT("FactoryOutpost.Entrance")))continue;
                if((Deck.InverseTransformPosition(L->GetComponentLocation()).X>0)!=(Pass%2==0))continue;
                Dir=L->mWallDirection.GetSafeNormal();
                const FVector Aim=L->GetComponentLocation()-Dir*245.;
                FHitResult H;
                if(!W->LineTraceSingleByChannel(H,Aim+FVector(0,0,1100),Aim-FVector(0,0,2200),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(QALanding),false,P))) continue;
                const FVector Entry=H.ImpactPoint+FVector(0,0,P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+8.);
                M->StopMovementImmediately();
                if(!P->TeleportTo(Entry,Dir.Rotation()))continue;
                C->SetControlRotation(Dir.Rotation());
                Start=Deck.InverseTransformPosition(H.ImpactPoint).Z;
                Ladder=L;
                break;
            }
        }
    }
    if(!Ladder.IsValid())return;
    const FVector Pos=Deck.InverseTransformPosition(P->GetActorLocation());
    const double Foot=Pos.Z-P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const bool Climb=M->IsClimbingOnLadder() && M->GetOnLadder()==Ladder.Get();
    if(Pass>=2 && Climb && Foot>Start+(0.-Start)*.51)Reverse=true;
    const double Phase=T-8.-Pass*8.;
    if(Phase>.5 && Phase<6.8){
        FRotator View=Dir.Rotation();
        View.Pitch=Climb?(Reverse?-60.:50.):(Reverse?0.:15.);
        C->SetControlRotation(View);
        P->AddMovementInput(Dir,Reverse?-1.f:1.f);
    }
    Rows+=FString::Printf(TEXT("%.3f,%d,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d\n"),T,Pass,Pos.X,Pos.Y,Foot,P->GetVelocity().Z,M->IsMovingOnGround(),Climb,Ladder->IsOverlappingActor(P),C->IsMoveInputIgnored(),Reverse);
}
static FDelegateHandle Handler=FWorldDelegates::OnWorldPostActorTick.AddStatic(&Tick);
}
