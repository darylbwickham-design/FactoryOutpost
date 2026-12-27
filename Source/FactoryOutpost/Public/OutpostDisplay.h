#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OutpostDisplay.generated.h"

struct FLanceRuntime;
struct FOutpostRigDeleter
{
    void operator()(FLanceRuntime* Runtime) const;
};

// Cosmetic actor. Building ownership, collision and payment live on the native carrier.
UCLASS(Transient, NotBlueprintable)
class FACTORYOUTPOST_API AOutpostDisplay : public AActor
{
    GENERATED_BODY()
public:
    AOutpostDisplay();
    virtual ~AOutpostDisplay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintCallable, Category="Factory Outpost|Visuals")
    bool InitializeDisplay(const FTransform& DeckFrame, int32 SettledStage, bool IncludeDeck = true);
    UFUNCTION(BlueprintCallable, Category="Factory Outpost|Visuals")
    void SetSettledStage(int32 Stage);
    UFUNCTION(BlueprintCallable, Category="Factory Outpost|Visuals")
    void SetVisualTime(float Seconds);
    void PlayVisualTransition(int32 FromStage,int32 ToStage,float ElapsedSeconds);
    void PlayServerVisualTransition(int32 FromStage,int32 ToStage,float StartServerSeconds,float Duration=0.f,
        int32 ReturnStage=INDEX_NONE);
    void PlayPulse(float StartServerSeconds);
    void ReleaseRig();
    static bool HasRigSource();
    static float StageEnd(int32 Stage);
    class UMaterialInstanceDynamic* GetRigPaint() const;
private:
    UPROPERTY() TObjectPtr<USceneComponent> Frame;
    TUniquePtr<FLanceRuntime,FOutpostRigDeleter> Rig;
    bool FinishPreparation();
    UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> LoadingShell;
    float PendingSeconds=0.f;
    double PreparationStart=0.;
    bool Preparing=false;
    float MotionFrom = 0.f;
    float MotionTo = 0.f;
    float MotionElapsed = 0.f;
    bool ServerClocked=false;
    float ServerStartSeconds=0.f;
    float ServerDuration=0.f;
    int32 ServerReturnStage=INDEX_NONE;
    float PulseStart=-BIG_NUMBER;
};
