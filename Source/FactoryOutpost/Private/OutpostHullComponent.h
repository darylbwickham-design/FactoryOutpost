#pragma once
#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "OutpostHullComponent.generated.h"

// Transient compound of simple boxes. This component has no mesh, render
// proxy, tick, replication or triangle data on either the client or server.
UCLASS(Transient)
class UOutpostHullComponent final : public UPrimitiveComponent
{
    GENERATED_BODY()
public:
    void Initialize(const TArray<struct FOutpostHullBox>& Boxes);
    virtual class UBodySetup* GetBodySetup() override;
    virtual FPrimitiveSceneProxy* CreateSceneProxy() override { return nullptr; }
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
private:
    UPROPERTY(Transient) TObjectPtr<class UBodySetup> Setup;
    FBox BoxBounds=FBox(ForceInit);
};
