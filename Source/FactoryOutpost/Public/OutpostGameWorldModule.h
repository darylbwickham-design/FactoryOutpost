#pragma once
#include "CoreMinimal.h"
#include "Module/GameWorldModule.h"
#include "OutpostGameWorldModule.generated.h"

UCLASS()
class FACTORYOUTPOST_API UOutpostGameWorldModule : public UGameWorldModule
{
    GENERATED_BODY()
public:
    UOutpostGameWorldModule();
    void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};
