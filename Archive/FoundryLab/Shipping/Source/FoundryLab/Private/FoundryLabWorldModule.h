#pragma once
#include "CoreMinimal.h"
#include "Module/GameWorldModule.h"
#include "FoundryLabWorldModule.generated.h"

UCLASS()
class UFoundryLabWorldModule : public UGameWorldModule
{
    GENERATED_BODY()
public:
    UFoundryLabWorldModule();
    virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};
