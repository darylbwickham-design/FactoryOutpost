#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "OutpostChecksCommandlet.generated.h"

UCLASS()
class UOutpostChecksCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    UOutpostChecksCommandlet();
    virtual int32 Main(const FString& Params) override;
};
