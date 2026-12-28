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
        if (!FoundryLab::RegisterPrimary(this, Error) || (FParse::Param(FCommandLine::Get(),TEXT("FoundryService")) && !FoundryLab::RegisterService(this, true, Error)))
        {
            UE_LOG(LogTemp, Error, TEXT("Workshop registration failed %s"), *Error);
        }
    }
    Super::DispatchLifecycleEvent(Phase);
}
