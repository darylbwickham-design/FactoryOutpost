#include "FoundryLabWorldModule.h"
#include "FoundryLabExample.h"

UFoundryLabWorldModule::UFoundryLabWorldModule()
{
    bRootModule = true;
}

void UFoundryLabWorldModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
    if (Phase == ELifecyclePhase::CONSTRUCTION)
    {
        FString Error;
        if (!FoundryLab::RegisterPrimary(this, Error) ||
    !FoundryLab::RegisterService(this, true, Error))
        {
            UE_LOG(LogTemp, Error, TEXT("Workshop registration failed %s"), *Error);
        }
    }
    Super::DispatchLifecycleEvent(Phase);
}
#include "Engine/World.h"
#include "OutpostProviderRegistry.h"
inline bool WorkshopActive(UWorld* World)
{
    auto* R = World ? World->GetSubsystem<UOutpostProviderRegistry>() : nullptr;
    return R && R->IsProfileReady() &&
        R->GetEffectiveProfile().Id == FName(TEXT("FoundryLab.Profile.Workshop"));
}
inline bool RequestPlates(APlayerController* Player)
{
    return UOutpostProviderLibrary::RequestOrder(Player, FName(TEXT("FoundryLab.Plates")));
}
#include "OutpostWorldState.h"
inline bool LinkContainer(AOutpostWorldState* S, FGuid Site,
                          AFGBuildableStorage* Store, TArray<FString>& Errors)
{
    return S && S->HasAuthority() && S->SetLinkedStorage(Site, Store, Errors);
}
struct TestRegistration : UGameWorldModule { void Check(UOutpostProfileAsset* MyCookedAsset) {
// In the owning UGameWorldModule during CONSTRUCTION, MyCookedAsset is
// a loaded UOutpostProfileAsset* reference to your Replace asset.
FString Error;
auto* Registry = GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
if (!Registry || !Registry->RegisterProfile(this, MyCookedAsset, Error))
{
    UE_LOG(LogTemp, Error, TEXT("Outpost registration failed %s"), *Error);
}
} };
