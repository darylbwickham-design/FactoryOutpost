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