#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Dom/JsonValue.h"
#include "OutpostWorldSubsystem.generated.h"

USTRUCT()
struct FOutpostDescriptorPresentation
{
    GENERATED_BODY()

    UPROPERTY() TObjectPtr<class UFGBuildingDescriptor> Descriptor;
    UPROPERTY() TObjectPtr<class UTexture2D> PreviousSmall;
    UPROPERTY() TObjectPtr<class UTexture2D> PreviousBig;
    UPROPERTY() TObjectPtr<class UTexture2D> AppliedIcon;
    UPROPERTY() FText PreviousName;
    UPROPERTY() FText PreviousDescription;
    UPROPERTY() FText AppliedName;
    UPROPERTY() FText AppliedDescription;
};

UCLASS()
class FACTORYOUTPOST_API UOutpostWorldSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    UFUNCTION(BlueprintCallable, Category="Factory Outpost|Diagnostics")
    FString CaptureNativeBuildings();
private:
    friend class UOutpostCampaignSite;
    friend class AOutpostWorldState;
    friend class UOutpostProviderLibrary;
    friend class UOutpostProviderRegistry;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<class UOutpostProvider>> Candidates;
    UPROPERTY(Transient) TObjectPtr<class UOutpostProvider> ActiveProvider;
    FString ActiveHash;
    FName RecipeProvider;
    class UOutpostProfile* (*CampaignBuildingProfile)(UObject*) = nullptr;
    bool CaptureHubFixture(TSharedRef<class FJsonObject> Report);
    void CaptureNativeSendUI(class AFGBuildableSpaceElevator* Elevator,TSharedRef<class FJsonObject> Report);
    bool CaptureCampaign(class AFGBuildableSpaceElevator* Elevator,TSharedRef<class FJsonObject> Report);
    bool InstallNativeBuildingReplacements();
    UPROPERTY(Transient) TArray<TObjectPtr<UClass>> ReplacedDescriptors;
    UPROPERTY(Transient) TArray<TObjectPtr<UClass>> OriginalBuildClasses;
    UPROPERTY(Transient) TArray<TObjectPtr<UClass>> ReplacementBuildClasses;
    UPROPERTY(Transient) TArray<FOutpostDescriptorPresentation> DescriptorPresentation;
    void BindMilestoneHud();
    void ReleaseMilestoneHud();
    void RefreshMilestoneHud();
    UFUNCTION() void ActiveMilestoneChanged(TSubclassOf<class UFGSchematic> ActiveSchematic);
    TWeakObjectPtr<class AFGSchematicManager> HudManager;
    TWeakObjectPtr<class UUserWidget> HudContainer;
    FTimerHandle HudBindTimer;
    FTimerHandle HudDeferred;
    FTimerHandle ProbeTimer;
    FTimerHandle ProbeTravelTimer;
    bool MenuFixtureStarted=false;
    bool MenuScreenshotRequested=false;
    int32 CaptureIndex = 0;
    bool FixtureAttempted = false;
    TArray<TWeakObjectPtr<AActor>> PendingHolograms;
    TArray<TSharedPtr<FJsonValue>> PlacementChecks;
    UPROPERTY(Transient) TObjectPtr<class UFGInventoryComponent> ProbeInventory;
    TArray<TSharedPtr<FJsonValue>> HubChecks;
    UPROPERTY(Transient) TObjectPtr<UClass> HubPendingSchematic;
    bool HubMilestoneLaunched=false;
    bool HubShipDeparted=false;
    float HubFixtureStartedAt=0.f;
    bool HubBenchAttempted=false;
    bool HubBenchPassed=false;
    bool HubFixtureComplete=false;
    bool HubFixturePassed=false;
    bool PaymentFixtureAttempted = false;
    bool VisualStarted = false;
    bool VisualReady = false;
    bool ScreenshotRequested = false;
    bool BeltsStarted = false;
    double BeltsStartedAt = 0;
    TArray<TWeakObjectPtr<AActor>> BeltSources;
    TWeakObjectPtr<UClass> BeltItem;
    bool BeltFlowComplete = false;
    bool SendFixtureRequested = false;
    bool NativeSendUiOpened=false;
    UPROPERTY(Transient) TObjectPtr<class UUserWidget> NativeSendWidget;
    int32 NativeSendUiTransitions=0;
    float NativeSendLastAction=0.f;
    TArray<TSharedPtr<FJsonValue>> CampaignHistory;
    FString CampaignLastPhase;
    float CampaignStartedAt=0.f;
    bool CampaignEndingOpened=false;
    double SendStartedAt = 0;
    FString SendTarget;
    FString ConfirmedSendTarget;
    bool SettingsFixtureAttempted = false;
    bool SaveFixtureRequested = false;
    bool SaveFixtureComplete = false;
    bool SaveFixturePassed = false;
    double SaveRequestedAt = 0;
};
