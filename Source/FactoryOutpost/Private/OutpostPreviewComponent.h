#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OutpostPreviewComponent.generated.h"

class AFGHologram;
class AFGBuildableTradingPost;
class UStaticMeshComponent;

// Per-preview data; native templates and other mods' holograms are never modified.
UCLASS()
class UOutpostPreviewComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    static bool IsOutpostPreview(const AFGHologram* Hologram);
    static AFGBuildableTradingPost* DockTarget(const AFGHologram* Hologram);
    static void Prepare(AFGHologram* Hologram);
    static void Refresh(AFGHologram* Hologram);
private:
    void Update();
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UStaticMeshComponent>> Parts;
};
