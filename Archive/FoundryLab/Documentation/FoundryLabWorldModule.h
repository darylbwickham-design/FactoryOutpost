#pragma once
#include "CoreMinimal.h"
#include "Module/GameWorldModule.h"



class UFoundryLabWorldModule : public UGameWorldModule
{
    using Super = UGameWorldModule;
public:
    UFoundryLabWorldModule();
    virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};
