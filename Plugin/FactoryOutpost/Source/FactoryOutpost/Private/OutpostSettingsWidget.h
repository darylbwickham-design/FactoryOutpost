#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OutpostProfile.h"
#include "OutpostSettingsWidget.generated.h"

class UComboBoxString;
class UTextBlock;
class UMultiLineEditableTextBox;
class UEditableTextBox;
class AFGPlayerController;

UCLASS()
class UOutpostSettingsWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static void Open(AFGPlayerController* Controller);
    void SetResult(const FString& Message);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override;
private:
    UFUNCTION() void LoadPreset();
    UFUNCTION() void RestoreBuildingRules();
    UFUNCTION() void FilterMilestones(const FText& Search);
    UFUNCTION() void PreviewTierAssignment();
    UFUNCTION() void Apply();
    UFUNCTION() void Close();
    UFUNCTION() void ApplyProgression();
    UFUNCTION() void SubmitOrder();
    void Populate(const UOutpostProfile* Profile);
    UPROPERTY(Transient) TObjectPtr<UComboBoxString> Presets;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> Status;
    UPROPERTY(Transient) TMap<EOutpostFeature,TObjectPtr<UComboBoxString>> Features;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UComboBoxString>> Inputs;
    UPROPERTY(Transient) TObjectPtr<UMultiLineEditableTextBox> ProgressionEditor;
    UPROPERTY(Transient) TObjectPtr<UEditableTextBox> ShipmentId;
    UPROPERTY(Transient) TObjectPtr<UEditableTextBox> LinkedStorageRange;
    UPROPERTY(Transient) TObjectPtr<UMultiLineEditableTextBox> PadRulesEditor;
    UPROPERTY(Transient) TObjectPtr<UComboBoxString> Milestones;
    UPROPERTY(Transient) TObjectPtr<UEditableTextBox> MilestoneTier;
    TMap<FString,FSoftObjectPath> MilestoneOptions;
    bool WasCursorVisible=false;
};
