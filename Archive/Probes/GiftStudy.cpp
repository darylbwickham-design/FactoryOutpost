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
    const bool Full=FParse::Param(FCommandLine::Get(),TEXT("QAFullMotion"));
    if(T>(Full?282.:55.)){ Next=1.e8; Record(TEXT("End of test")); FPlatformMisc::RequestExit(false); return; }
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
        const FVector SpawnLocation=Deck.TransformPosition(FVector(100.,0.,1150.));
        if(!Spawned) for(TActorIterator<AFGGiftRainSpawner> I(W);I;++I) {
            Spawned=true;
            Sample=I->SpawnRandomGiftAtLocation(SpawnLocation);
            Record(TEXT("Spawner ")+I->GetName()+TEXT(" result ")+GetNameSafe(Sample.Get()));
            break;
        }
        if(!Sample.IsValid()) for(TActorIterator<AFGFallingGiftBundle> I(W);I;++I)
            if(FVector::Dist2D(I->GetActorLocation(),SpawnLocation)<5.) {Sample=*I;break;}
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

        auto Block=[&](FVector P,FVector Ext,ECollisionChannel Channel) {
            auto* A=W->SpawnActor<AActor>();
            auto* Box=NewObject<UBoxComponent>(A,NAME_None,RF_Transient);
            A->AddInstanceComponent(Box); A->SetRootComponent(Box);
            Box->SetMobility(EComponentMobility::Movable); Box->SetBoxExtent(Ext);
            Box->SetWorldLocation(P); Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
            Box->SetCollisionObjectType(Channel); Box->SetGenerateOverlapEvents(false);Box->RegisterComponent();
            return A;
        };
        auto Check=[&](const TCHAR* Label,int32 Pose,bool Commit){
            const FVector Before=G->GetActorLocation();
            FString Why;const int32 OldReward=Reward();
            double Start=FPlatformTime::Seconds();
            bool Ok=FOutpostShell::Clear(*Rift,Pose,1,Why,Commit);
            double Ms=(FPlatformTime::Seconds()-Start)*1000.;
            Record(FString::Printf(TEXT("Check %s pose %d commit %d pass %d moved %d rewardSame %d timeMs %.3f reason %s"),Label,Pose,Commit,Ok,
                !G->GetActorLocation().Equals(Before,.1),OldReward==Reward(),Ms,*Why));
        };
        static bool Falling=false;
        if(!Falling && Flag(TEXT("mIsFalling"))==1 && Deck.InverseTransformPosition(G->GetActorLocation()).Z<1300.){
            Falling=true; Check(TEXT("airborne"),4,true);
        }
        if(T>24. && !Early && Flag(TEXT("mHasLanded"))==1){
            Early=true;
            Report();
            for(int32 N=0;N<=8;++N)Check(TEXT("preflight"),N,false);
            if(!Full){
                auto* A=Block(Deck.TransformPosition(FVector(550.,-952.63,21000.)),FVector(40.),ECC_Vehicle);
                Check(TEXT("vehicle"),8,true); A->Destroy();
                auto* Rider=Block(G->GetActorLocation()+FVector(0.,0.,169.),FVector(24.),ECC_Vehicle);
                Check(TEXT("rider"),8,true); Rider->Destroy();
                TArray<AActor*> Ring;
                const FVector O=Deck.GetLocation();
                for(int S:{-1,1}) {
                    Ring.Add(Block(O+FVector(S*2900.,0.,-100.),FVector(1550.,5000.,300.),ECC_WorldDynamic));
                    Ring.Add(Block(O+FVector(0.,S*2900.,-100.),FVector(5000.,1550.,300.),ECC_WorldDynamic));
                }
                Check(TEXT("noLanding"),8,true);
                for(auto* B:Ring) B->Destroy();
                Check(TEXT("afterClear"),8,true);
                Check(TEXT("repeat"),8,true);
                Report();
            }
        }
        if(!Full) break;
        if(!PhaseSet && T>29.) {
            auto* P=LoadObject<UFGGamePhase>(nullptr,TEXT("/Game/FactoryGame/GamePhases/GP_Project_Assembly_Phase_5.GP_Project_Assembly_Phase_5"));
            PhaseSet=true;
            Record(P && Phase->UpdateCurrentGamePhase(P,true)?TEXT("Set native phase 5 for isolated motion test"):TEXT("Phase selection failed"));
        }
        const FString Key=FString::Printf(TEXT("from %d target %d installed %d pending %d rev %d blocker %s"),V.FromStage,V.ToStage,V.Settlement.Installed,V.Settlement.Pending,int32(V.Settlement.Revision),*V.Settlement.Obstruction);
        if(Key!=Last){Record(Key); Last=Key; Report();}
        if(!Placed && T>245.) {
            Placed=true;
            Test=Block(Deck.TransformPosition(FVector(550.,-952.63,21000.)),FVector(40.),ECC_Vehicle);
            Record(TEXT("Vehicle-channel box placed at final fin: ")+Test->GetName());
        }
        if(!Removed && T>265. && Test.IsValid()) {Removed=true; Test->Destroy(); Record(TEXT("Removed QA box")); }
        if(!Final && T>276.) {
            Final=true; Report();
            auto Solid=[&](FVector Point) {
                return W->OverlapBlockingTestByChannel(Deck.TransformPosition(Point),FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(6.));
            };
            Record(FString::Printf(TEXT("Physical drum %d fin %d bore %d split %d"),Solid(FVector(523.,0.,200.)),Solid(FVector(550.,-952.63,21000.)),Solid(FVector(0.,0.,5200.)),Solid(FVector(0.,0.,21000.))));
        }
        break;
    }
}
static FDelegateHandle Handler=FWorldDelegates::OnWorldPostActorTick.AddStatic(&Pump);
}
