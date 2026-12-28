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
#include "Misc/FileHelper.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "OutpostCarrierComponent.h"
#include "OutpostWorldState.h"
#include "FGGamePhase.h"
#include "FGGamePhaseManager.h"
#include "FGInventoryComponent.h"
#include "FGBuildableSubsystem.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Buildables/FGBuildableStorage.h"
#include "FGSaveSession.h"
#include "FGSaveSystem.h"
#include "FGDismantleInterface.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostDisplay.h"
#include "OutpostProfile.h"
#include "OutpostDeckGeometry.h"
namespace QaServices
{
static void Record(const FString& S)
{
    FFileHelper::SaveStringToFile(S+TEXT("\n"),*(FPaths::ProjectSavedDir()/TEXT("qa-services.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
}
static void Check(const TCHAR* Id,bool Pass) { Record(FString(Pass?TEXT("PASS "):TEXT("FAIL "))+Id); }
static void InspectDisassembly(AFGBuildable* Actor,const TCHAR* Label)
{
    if(!IsValid(Actor)){Record(TEXT("No dismantle target"));return;}
    TArray<FInventoryStack> Refund;
    IFGDismantleInterface::Execute_GetDismantleRefund(Actor,Refund,false);
    int32 Items=0;
    for(const auto& Stack:Refund)Items+=Stack.NumItems;
    TArray<AActor*> Children;
    IFGDismantleInterface::Execute_GetChildDismantleActors(Actor,Children);
    const bool Allowed=IFGDismantleInterface::Execute_CanDismantle(Actor);
    Record(FString::Printf(TEXT("%s allowed=%d refund rows=%d items=%d child actors=%d"),Label,Allowed,Refund.Num(),Items,Children.Num()));
    if(Allowed)IFGDismantleInterface::Execute_Dismantle(Actor);
}
static int32 CountDisplays(UWorld* W)
{
    int32 Count=0;
    for(TActorIterator<AOutpostDisplay> It(W);It;++It)if(IsValid(*It)&&!It->IsHidden()&&!It->IsActorBeingDestroyed())++Count;
    return Count;
}
static void Tick(UWorld* W,ELevelTick,float)
{
    static const bool Load=FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostQACleanup"));
    static const bool Enabled=(Load || FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostQAServices"))) &&
        FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostProbe")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NoSteam")) &&
        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()).Contains(TEXT("HWPlayQA/Profiles/services")) &&
        FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("HWPlayQA/Diagnostic/"));
    if(!Enabled || !W || W->GetNetMode()!=NM_Standalone || !W->IsGameWorld())return;
    static int32 Step=0;
    const double T=W->GetTimeSeconds();
    if(Step>=5 || T<6+Step*6 || !W->GetName().Contains(TEXT("Persistent_Level")))return;
    auto* State=AOutpostWorldState::Get(W);
    auto* Phase=AFGGamePhaseManager::Get(W);
    auto* Factory=AFGBuildableSubsystem::Get(W);
    if(!State || !Phase || !Factory)return;
    const int32 At=Step++;
    Record(FString::Printf(TEXT("world %.3f, %d site(s), %d active display(s), profile %s"),T,State->GetSites().Num(),CountDisplays(W),*State->GetBuildingSelection().ProfileId.ToString()));
    FOutpostSiteState Hub,Rift;
    for(const auto& S:State->GetSites()){ if(S.Hub)Hub=S; if(S.Rift)Rift=S; }
    static TWeakObjectPtr<AFGBuildableStorage> Source,Equipment;
    static TWeakObjectPtr<AFGBuildableTradingPost> OldHub;
    static TWeakObjectPtr<AFGBuildableSpaceElevator> OldRift;
    static bool Released=false;
    TArray<FString> Errors;
    TArray<FRemainingPhaseCost> Due; Phase->GetRemainingPhaseCosts(Due);
    TArray<FOutpostAnchor> Pads;
    State->GetSockets(Hub.Id,Pads);
    if(At==0){
        Check(TEXT("two separate saved carriers"),Hub.Hub && Rift.Rift && Hub.Id!=Rift.Id);
        if(!Hub.Hub || !Rift.Rift || Pads.Num()!=12 || Due.IsEmpty()) {Step=5; Record(TEXT("Invalid disposable input")); FPlatformMisc::RequestExit(false);return;}
        OldHub=Hub.Hub.Get();OldRift=Rift.Rift.Get();
        Check(TEXT("12 available named pads"),Pads.Num()==12);
        if(!Load){
            auto* Class=LoadClass<AFGBuildableStorage>(nullptr,TEXT("/Game/FactoryGame/Buildable/Factory/StorageContainerMk1/Build_StorageContainerMk1.Build_StorageContainerMk1_C"));
            auto Spawn=[&](FTransform L)->AFGBuildableStorage*{
                if(!Class)return nullptr;
                auto* A=Cast<AFGBuildableStorage>(Factory->BeginSpawnBuildable(Class,L));
                if(A)A->FinishSpawning(L);
                return A;
            };
            Source=Spawn(FTransform(OutpostDeckFrame(*Rift.Rift).TransformPosition(FVector(0.,2700.,0.))));
            Equipment=Spawn(Pads[0].LocalTransform);
            if(!Source.IsValid() || !Equipment.IsValid() || !Source->GetStorageInventory()){Step=5; Record(TEXT("Container spawn failed")); FPlatformMisc::RequestExit(false);return;}
            Check(TEXT("disabled linked delivery rejected"),!State->SetLinkedStorage(Rift.Id,Source.Get(),Errors));
            auto* Profile=NewObject<UOutpostProfile>(State);
            Profile->Id=TEXT("factoryoutpost.test.linked");
            FOutpostFeatureRule Rule; Rule.Feature=EOutpostFeature::LinkedStorage; Rule.Override=EOutpostOverride::Enabled; Profile->Features.Add(Rule);
            Check(TEXT("linked profile registered"),State->RegisterProfile(TEXT("factoryoutpost"),Profile,Errors));
            Check(TEXT("linked profile applied"),State->ApplyBuildingProfile(Profile->Id,Errors));
            Check(TEXT("distant container rejected"),!State->SetLinkedStorage(Rift.Id,Equipment.Get(),Errors));
            Check(TEXT("near container linked"),State->SetLinkedStorage(Rift.Id,Source.Get(),Errors));
            for(auto& E:Errors) Record(E);
            FTransform Pose;
            Check(TEXT("reserve pad"),State->ReserveSocket(Hub.Id,Pads[0].Id,TEXT("factoryoutpost"),Equipment.Get(),Pose,Errors));
            for(auto& E:Errors) Record(E);
            Check(TEXT("second actor on same pad refused"),!State->ReserveSocket(Hub.Id,Pads[0].Id,TEXT("factoryoutpost"),Source.Get(),Pose,Errors));
            Check(TEXT("same actor on two pads refused"),!State->ReserveSocket(Hub.Id,Pads[1].Id,TEXT("factoryoutpost"),Equipment.Get(),Pose,Errors));
            Check(TEXT("30 due before linked transfer"),Due[0].RemainingCost==30);
            Check(TEXT("7 matching items supplied"),Source->GetStorageInventory()->AddStack(FInventoryStack(7,Due[0].ItemClass),true)==7);
        }else{
            Source=Cast<AFGBuildableStorage>(Rift.LinkedStorage.Get());
            if(Hub.Sockets.Num()==1)Equipment=Cast<AFGBuildableStorage>(Hub.Sockets[0].Occupant.Get());
            Check(TEXT("restored link and one occupied seat"),Source.IsValid() && Equipment.IsValid() && Hub.Sockets[0].SocketId==Pads[0].Id);
            Check(TEXT("23 due after reload"),Due[0].RemainingCost==23);
            if(Source.IsValid() && Equipment.IsValid()){
                FTransform Pose;
                Check(TEXT("cannot steal restored occupied seat"),!State->ReserveSocket(Hub.Id,Pads[0].Id,TEXT("factoryoutpost"),Source.Get(),Pose,Errors));
                Check(TEXT("wrong owner cannot release"),!State->ReleaseSocket(Hub.Id,Pads[0].Id,Source.Get()));
                Released=State->ReleaseSocket(Hub.Id,Pads[0].Id,Equipment.Get());
                Check(TEXT("release by saved occupant"),Released);
                Check(TEXT("disconnect storage"),State->SetLinkedStorage(Rift.Id,nullptr,Errors));
            }
        }
    }
    if(At==1 && !Load && Source.IsValid() && !Due.IsEmpty()){
        Check(TEXT("linked storage debited exactly seven"),Source->GetStorageInventory()->GetNumItems(Due[0].ItemClass)==0 && Due[0].RemainingCost==23);
        if(auto* Session=UFGSaveSession::Get(W))Session->SaveGame(TEXT("OutpostServices"),FOnSaveGameComplete::CreateLambda([](bool Success,const FText&,void*){Check(TEXT("services saved"),Success);}),nullptr);
    }
    if(At==2 && !Load && !Due.IsEmpty()) Check(TEXT("no repeated debit"),Due[0].RemainingCost==23);
    if(Load && Released)
    {
        if(At==1)InspectDisassembly(OldRift.Get(),TEXT("Rift"));
        if(At==2){
            Check(TEXT("Rift retired and no visible rig"),(!OldRift.IsValid() || OldRift->GetIsDismantled()) && CountDisplays(W)==0);
            InspectDisassembly(OldHub.Get(),TEXT("HUB"));
        }
        if(At==4){
            Check(TEXT("HUB retired"),!OldHub.IsValid() || OldHub->GetIsDismantled());
            Check(TEXT("no remaining display"),CountDisplays(W)==0);
            Check(TEXT("storage and released occupant survive"),Equipment.IsValid() && Source.IsValid());
        }
    }
    if(At==4) FPlatformMisc::RequestExit(false);
}
static FDelegateHandle Handler=FWorldDelegates::OnWorldPostActorTick.AddStatic(&Tick);
}
