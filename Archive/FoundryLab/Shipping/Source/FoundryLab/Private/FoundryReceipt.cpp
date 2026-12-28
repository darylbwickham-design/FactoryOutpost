#include "Modules/ModuleManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "OutpostProviderRegistry.h"
#include "OutpostWorldState.h"
#include "OutpostProvider.h"
#include "Resources/FGItemDescriptor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CoreDelegates.h"

namespace FoundryReceipt
{
static void Report()
{
    static bool Done=false;
    if (Done || !FParse::Param(FCommandLine::Get(),TEXT("FoundryReceipt")) || !GEngine) return;
    for (const auto& C:GEngine->GetWorldContexts())
    {
        UWorld* W=C.World();
        if (!W || !W->IsGameWorld()) continue;
        auto* R=W->GetSubsystem<UOutpostProviderRegistry>();
        auto* S=AOutpostWorldState::Get(W);
        if (!R || !R->IsProfileReady() || !S || !S->HasAuthority() || !S->SupportsWorldPlan()) continue;
        const auto State=R->GetEffectiveProfile();
        const auto Orders=R->GetOrders();
        const auto Guide=R->GetGuide();
        const auto* H=S->GetBuildingProfile();
        bool Valid=!UOutpostPlan::Bridge() && State.Id==TEXT("FoundryLab.Profile.Workshop") &&
            State.ProviderId==TEXT("FoundryLab.Provider") && !State.Vanilla && !State.Fingerprint.IsEmpty() &&
            Orders.Num()==1 && Orders[0].Id==TEXT("FoundryLab.Plates") &&
            Orders[0].Cost.Num()==1 && Orders[0].Cost[0].Amount==10 && Orders[0].Cost[0].ItemClass &&
            Orders[0].Cost[0].ItemClass->GetName()==TEXT("Desc_IronPlate_C") &&
            Guide.Num()==1 && Guide[0].Shipment==EOutpostShipmentAction::Order && Guide[0].Order==Orders[0].Id &&
            UOutpostProviderLibrary::MotionIndex(Guide[0].Movement)==2 &&
            UOutpostProviderLibrary::Control(W,false)==EOutpostControl::Native &&
            UOutpostProviderLibrary::Control(W,true)==EOutpostControl::Native && H &&
            R->GetDiagnostics().IsEmpty();
        const bool Service=FParse::Param(FCommandLine::Get(),TEXT("FoundryService"));
        Valid=Valid && (Service?(State.Extensions.Num()==1 && State.Extensions[0]==TEXT("FoundryLab.Profile.Service") &&
            H->LinkedStorageRange==4200.f && !H->IsInputEnabled(TEXT("factoryoutpost.input.06"))):State.Extensions.IsEmpty() &&
            H->IsInputEnabled(TEXT("factoryoutpost.input.06")));
        const FString Line=FString::Printf(TEXT("Valid=%d Profile=%s Provider=%s Fingerprint=%s World=%s Orders=%d Guide=%d Extensions=%d Completed=%d Input06=%d Range=%.0f"),
            int32(Valid),*State.Id.ToString(),*State.ProviderId.ToString(),*State.Fingerprint,*W->GetName(),
            Orders.Num(),Guide.Num(),State.Extensions.Num(),S->GetCompletedOrders().Num(),
            int32(H && H->IsInputEnabled(TEXT("factoryoutpost.input.06"))),H?H->LinkedStorageRange:0.f);
        UE_LOG(LogTemp,Display,TEXT("FoundryReceipt %s"),*Line);
        Done=FFileHelper::SaveStringToFile(Line,*(FPaths::ProjectSavedDir()/TEXT("FoundryReceipt.txt")));
    }
}
static FDelegateHandle Handle=FCoreDelegates::OnEndFrame.AddStatic(&Report);
}
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
namespace FoundryPayment
{
static void Attempt()
{
    if (GEngine && FParse::Param(FCommandLine::Get(),TEXT("FoundrySettle")) && FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("OUTPOST_QA_ROOT/Consumer/HWPlayQA/Diagnostic/")))
    {
        for (const auto& Context:GEngine->GetWorldContexts())
        {
            UWorld* Play=Context.World();
            if (!Play || !Play->IsGameWorld() || !Play->GetName().Contains(TEXT("Persistent_Level"))) continue;
            if (Play->GetTimeSeconds()>=110.f) { FPlatformMisc::RequestExit(false);return; }
        }
    }
    static bool Done=false;
    static int32 Frame=0;
    if (Done || !GEngine || !FParse::Param(FCommandLine::Get(),TEXT("FoundryPay")) ||
        !FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("OUTPOST_QA_ROOT/Consumer/HWPlayQA/")) ||
        !FParse::Param(FCommandLine::Get(),TEXT("NoSteam")) || !FParse::Param(FCommandLine::Get(),TEXT("NoSound"))) return;
    for (const auto& C:GEngine->GetWorldContexts())
    {
        UWorld* W=C.World();
        if (!W || !W->IsGameWorld() || W->GetTimeSeconds()<18.f) continue;
        auto* R=W->GetSubsystem<UOutpostProviderRegistry>();
        auto* S=AOutpostWorldState::Get(W);
        if (!R || !S || !S->HasAuthority() || !R->IsProfileReady() ||
            R->GetEffectiveProfile().Id!=TEXT("FoundryLab.Profile.Workshop")) continue;
        auto* PC=W->GetFirstPlayerController();
        auto* P=PC?Cast<AFGCharacterPlayer>(PC->GetPawn()):nullptr;
        if (!P || !P->GetInventory()) continue;
        auto* Bag=P->GetInventory();
        const auto Orders=R->GetOrders();
        if (Orders.Num()!=1 || Orders[0].Cost.Num()!=1) continue;
        for (auto& Site:S->GetSites())
        {
            if (!IsValid(Site.Rift.Get())) continue;
            const auto Transform=Site.Rift->GetActorTransform();
            const auto Terminal=Transform.TransformPosition(FVector(-3379,-592,328));
            ++Frame;
            if (Frame==1)
            {
                P->GetCharacterMovement()->DisableMovement();
                P->SetActorLocation(Transform.TransformPosition(FVector(-3140,-592,270)),false,nullptr,ETeleportType::TeleportPhysics);
            }
            FVector Eye;FRotator Facing;PC->GetPlayerViewPoint(Eye,Facing);
            PC->SetControlRotation((Terminal-Eye).Rotation());
            if (Frame<15) return;
            Done=true;
            const auto Plate=Orders[0].Cost[0].ItemClass;
            const auto Id=Orders[0].Id;
            const auto Added=Bag->AddStack(FInventoryStack(20,Plate),true);
            const int32 Start=Bag->GetNumItems(Plate);
            TArray<FString> Errors;
            bool Paid=S->SubmitOrder(Id,P,Errors);
            const FString Reason=FString::Join(Errors,TEXT(" | "));
            int32 After=Bag->GetNumItems(Plate);
            bool Again=S->SubmitOrder(Id,P,Errors);
            int32 End=Bag->GetNumItems(Plate);
            const bool Ok=Added==20 && Paid && Start-After==10 && After==End && !Again &&
                S->GetCompletedOrders().Num()==1 && S->GetCompletedOrders().Contains(Id);
            FString Line=FString::Printf(TEXT("Valid=%d Paid=%d Before=%d After=%d DuplicateAccepted=%d End=%d Completed=%d Reason=%s DuplicateReason=%s CameraDistance=%.1f"),
                int32(Ok),int32(Paid),Start,After,int32(Again),End,S->GetCompletedOrders().Num(),*Reason,*FString::Join(Errors,TEXT(" | ")),FVector::Dist(Eye,Terminal));
            FFileHelper::SaveStringToFile(Line,*(FPaths::ProjectSavedDir()/TEXT("FoundryPayment.txt")));
            return;
        }
    }
}
static FDelegateHandle Handle=FCoreDelegates::OnEndFrame.AddStatic(&Attempt);
}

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
