#pragma once
#include "FoundryLabWorldModule.h"
#include "Commandlets/Commandlet.h"
#include "FoundryChecksCommandlet.generated.h"

UCLASS()
class UFoundryTestSource final : public UFoundryLabWorldModule
{
 GENERATED_BODY()
public:
 void SeedOwner(FName Owner){SetOwnerModReference(Owner);}
};

UCLASS()
class UFoundryChecksCommandlet final : public UCommandlet
{
 GENERATED_BODY()
public:
 UFoundryChecksCommandlet();
 virtual int32 Main(const FString& Params) override;
};