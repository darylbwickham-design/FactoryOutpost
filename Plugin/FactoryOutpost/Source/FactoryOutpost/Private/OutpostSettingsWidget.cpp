#include "OutpostSettingsWidget.h"
#include "OutpostSettingsRemoteCall.h"
#include "OutpostWorldState.h"
#include "OutpostProfileLibrary.h"
#include "FGPlayerController.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "InputCoreTypes.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/EditableTextBox.h"
#include "JsonObjectConverter.h"

void UOutpostSettingsWidget::Open(AFGPlayerController* Controller)
{
    if (!Controller || !Controller->IsLocalController()) return;
    TArray<UUserWidget*> Existing;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Controller,Existing,StaticClass(),false);
    for (auto* Widget:Existing) if (Widget->GetOwningPlayer()==Controller) return;
    if (auto* Widget=CreateWidget<UOutpostSettingsWidget>(Controller,StaticClass())) Widget->AddToViewport(100);
}

TSharedRef<SWidget> UOutpostSettingsWidget::RebuildWidget()
{
    if (!WidgetTree) WidgetTree=NewObject<UWidgetTree>(this,TEXT("WidgetTree"));
    SetIsFocusable(true);
    auto* Border=WidgetTree->ConstructWidget<UBorder>();
    Border->SetBrushColor(FLinearColor(.025,.035,.04,.98)); Border->SetPadding(FMargin(24));
    WidgetTree->RootWidget=Border;
    const FVector2D Viewport=UWidgetLayoutLibrary::GetViewportSize(this);
    const float Scale=FMath::Max(.1f,UWidgetLayoutLibrary::GetViewportScale(this));
    auto* Size=WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(FMath::Min(760.,Viewport.X*.9/Scale));
    Size->SetHeightOverride(FMath::Min(760.,Viewport.Y*.85/Scale)); Border->SetContent(Size);
    auto* Rows=WidgetTree->ConstructWidget<UVerticalBox>(); Size->SetContent(Rows);
    const auto Text=[&](const FText& Value)
    {
        auto* Widget=WidgetTree->ConstructWidget<UTextBlock>(); Widget->SetText(Value); Widget->SetAutoWrapText(true); Rows->AddChild(Widget); return Widget;
    };
    Text(NSLOCTEXT("FactoryOutpost","SettingsTitle","Factory Outpost — world settings"));
    Text(NSLOCTEXT("FactoryOutpost","InheritHelp","Inherit follows vanilla unlocks and event conditions. Enabled preserves those unlocks. Changes apply to this world."));
    if (const auto* State=AOutpostWorldState::Get(this))
        Text(FText::FromString(FString::Printf(TEXT("Building: %s\nProgression: %s"),*State->GetBuildingSelection().ProfileId.ToString(),*State->GetProgressionSelection().ProfileId.ToString())));
    Presets=WidgetTree->ConstructWidget<UComboBoxString>();
    if (const auto* State = AOutpostWorldState::Get(this))
        for (const FName Id : State->GetRegisteredProfiles()) Presets->AddOption(Id.ToString());
    Presets->SetSelectedIndex(0);
    Rows->AddChild(Presets);
    auto* Load=WidgetTree->ConstructWidget<UButton>(); auto* LoadText=WidgetTree->ConstructWidget<UTextBlock>();
    LoadText->SetText(NSLOCTEXT("FactoryOutpost","LoadPreset","Preview selected preset")); Load->SetContent(LoadText); Rows->AddChild(Load);
    Load->OnClicked.AddDynamic(this,&UOutpostSettingsWidget::LoadPreset);
    auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>();
    Rows->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    auto* Options=WidgetTree->ConstructWidget<UVerticalBox>(); Scroll->AddChild(Options);
    const auto AddOption=[&](const FText& Label)
    {
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>(); Options->AddChild(Row);
        auto* Name=WidgetTree->ConstructWidget<UTextBlock>(); Name->SetText(Label); Name->SetMinDesiredWidth(300); Row->AddChild(Name);
        auto* Choice=WidgetTree->ConstructWidget<UComboBoxString>();
        for (const TCHAR* Value:{TEXT("Inherit"),TEXT("Enabled"),TEXT("Disabled")}) Choice->AddOption(Value);
        Choice->SetSelectedIndex(0); Row->AddChild(Choice); return Choice;
    };
    const FText Labels[]={
        NSLOCTEXT("FactoryOutpost","CraftBench","Craft Bench"),NSLOCTEXT("FactoryOutpost","Storage","Personal storage"),
        NSLOCTEXT("FactoryOutpost","Locker","Customization locker"),NSLOCTEXT("FactoryOutpost","Toilet","Toilet"),
        NSLOCTEXT("FactoryOutpost","Calendar","Event calendar"),NSLOCTEXT("FactoryOutpost","MiniGame","Mini-game"),
        NSLOCTEXT("FactoryOutpost","MilestoneShip","Milestone ship"),NSLOCTEXT("FactoryOutpost","BiomassPower","Biomass burners"),
        NSLOCTEXT("FactoryOutpost","Respawn","HUB respawn"),NSLOCTEXT("FactoryOutpost","ManualDelivery","Manual delivery"),
        NSLOCTEXT("FactoryOutpost","ConveyorInputs","Conveyor delivery"),NSLOCTEXT("FactoryOutpost","LinkedStorage","Linked storage"),
        NSLOCTEXT("FactoryOutpost","PackDockedRift","Pack docked Rift with HUB"),
        NSLOCTEXT("FactoryOutpost","RiftCentreSnap","Centre platform placement"),
        NSLOCTEXT("FactoryOutpost","RiftIndependentPlacement","Independent Rift placement"),
        NSLOCTEXT("FactoryOutpost","WorkshopPads","Workshop pads"),
        NSLOCTEXT("FactoryOutpost","SharedDockMarker","Use the HUB marker for a docked Rift")};
    static_assert(UE_ARRAY_COUNT(Labels) == static_cast<int32>(EOutpostFeature::SharedDockMarker) + 1);
    for (int32 I=0;I<UE_ARRAY_COUNT(Labels);++I) Features.Add(static_cast<EOutpostFeature>(I),AddOption(Labels[I]));
    for (const auto& Anchor:UOutpostLayoutLibrary::GetConveyorAnchors(100.f))
        Inputs.Add(Anchor.Id,AddOption(FText::Format(NSLOCTEXT("FactoryOutpost","InputLabel","Conveyor input {0}"),FText::AsNumber(Inputs.Num()+1))));
    auto* RangeLabel=WidgetTree->ConstructWidget<UTextBlock>();
    RangeLabel->SetText(NSLOCTEXT("FactoryOutpost","StorageRange","Linked storage range in metres"));
    Options->AddChild(RangeLabel);
    LinkedStorageRange=WidgetTree->ConstructWidget<UEditableTextBox>();
    LinkedStorageRange->SetText(FText::FromString(TEXT("35")));
    Options->AddChild(LinkedStorageRange);
    auto* PadLabel=WidgetTree->ConstructWidget<UTextBlock>();
    PadLabel->SetText(NSLOCTEXT("FactoryOutpost","PadRules","Workshop pad policies and construction bills (JSON)"));
    Options->AddChild(PadLabel);
    PadRulesEditor=WidgetTree->ConstructWidget<UMultiLineEditableTextBox>();
    Options->AddChild(PadRulesEditor);
    auto* Reset=WidgetTree->ConstructWidget<UButton>();
    auto* ResetLabel=WidgetTree->ConstructWidget<UTextBlock>();
    ResetLabel->SetText(NSLOCTEXT("FactoryOutpost","DiscardBuildingEdits","Discard building edits"));
    Reset->SetContent(ResetLabel);
    Reset->OnClicked.AddDynamic(this,&UOutpostSettingsWidget::RestoreBuildingRules);
    Options->AddChild(Reset);
    auto* ProgressionLabel=WidgetTree->ConstructWidget<UTextBlock>();
    ProgressionLabel->SetAutoWrapText(true);
    ProgressionLabel->SetText(FText::FromString(TEXT("Progression definition. Paste a registered profile ID or edit the tiers, orders and native bills below. Use factoryoutpost.vanilla to restore native progression.")));
    Options->AddChild(ProgressionLabel);
    auto* MilestoneSearch=WidgetTree->ConstructWidget<UEditableTextBox>();
    MilestoneSearch->SetHintText(NSLOCTEXT("FactoryOutpost","FindMilestone","Search installed milestones"));
    MilestoneSearch->OnTextChanged.AddDynamic(this,&UOutpostSettingsWidget::FilterMilestones);
    Options->AddChild(MilestoneSearch);
    Milestones=WidgetTree->ConstructWidget<UComboBoxString>();
    Options->AddChild(Milestones);
    MilestoneTier=WidgetTree->ConstructWidget<UEditableTextBox>();
    MilestoneTier->SetHintText(NSLOCTEXT("FactoryOutpost","NewTier","New tier, 0 to 9"));
    Options->AddChild(MilestoneTier);
    auto* StageTier=WidgetTree->ConstructWidget<UButton>();
    auto* StageTierLabel=WidgetTree->ConstructWidget<UTextBlock>();
    StageTierLabel->SetText(NSLOCTEXT("FactoryOutpost","PreviewTierAssignment","Add tier change to draft"));
    StageTier->SetContent(StageTierLabel);
    StageTier->OnClicked.AddDynamic(this,&UOutpostSettingsWidget::PreviewTierAssignment);
    Options->AddChild(StageTier);
    FilterMilestones(FText::GetEmpty());
    ProgressionEditor=WidgetTree->ConstructWidget<UMultiLineEditableTextBox>();
    Options->AddChild(ProgressionEditor);
    if (const auto* State=AOutpostWorldState::Get(this))
    {
        const auto Selection=State->GetProgressionSelection();
        const auto Saved=FJsonObjectConverter::UStructToJsonObject(Selection);
        if (Saved)
        {
            auto Editable=MakeShared<FJsonObject>();
            for (const TCHAR* Field : {TEXT("tiers"), TEXT("orders"), TEXT("nativeBills")})
                if (const auto* Value=Saved->Values.Find(Field)) Editable->SetField(Field,*Value);
            FString Definition;
            FJsonSerializer::Serialize(Editable,TJsonWriterFactory<>::Create(&Definition));
            ProgressionEditor->SetText(FText::FromString(Definition));
        }
    }
    const auto AddButton=[&](const FText& Label)
    {
        auto* Button=WidgetTree->ConstructWidget<UButton>();
        auto* Caption=WidgetTree->ConstructWidget<UTextBlock>();
        Caption->SetText(Label);
        Button->SetContent(Caption);
        Options->AddChild(Button);
        return Button;
    };
    AddButton(NSLOCTEXT("FactoryOutpost","ApplyProgression","Apply progression"))
        ->OnClicked.AddDynamic(this,&UOutpostSettingsWidget::ApplyProgression);
    ShipmentId=WidgetTree->ConstructWidget<UEditableTextBox>();
    ShipmentId->SetHintText(NSLOCTEXT("FactoryOutpost","OrderId","Shipment ID"));
    Options->AddChild(ShipmentId);
    AddButton(NSLOCTEXT("FactoryOutpost","SubmitShipment","Deliver shipment from inventory"))
        ->OnClicked.AddDynamic(this,&UOutpostSettingsWidget::SubmitOrder);
    Status=Text(NSLOCTEXT("FactoryOutpost","ApplyHelp","Apply validates inventories, connected belts and access before changing buildings."));
    auto* ApplyButton=WidgetTree->ConstructWidget<UButton>(); auto* ApplyText=WidgetTree->ConstructWidget<UTextBlock>();
    ApplyText->SetText(NSLOCTEXT("FactoryOutpost","Apply","Apply building settings")); ApplyButton->SetContent(ApplyText); Rows->AddChild(ApplyButton);
    ApplyButton->OnClicked.AddDynamic(this,&UOutpostSettingsWidget::Apply);
    auto* CloseButton=WidgetTree->ConstructWidget<UButton>(); auto* CloseText=WidgetTree->ConstructWidget<UTextBlock>();
    CloseText->SetText(NSLOCTEXT("FactoryOutpost","Close","Close")); CloseButton->SetContent(CloseText); Rows->AddChild(CloseButton);
    CloseButton->OnClicked.AddDynamic(this,&UOutpostSettingsWidget::Close);
    if (const auto* State=AOutpostWorldState::Get(this)) Populate(State->GetBuildingProfile());
    return Super::RebuildWidget();
}
void UOutpostSettingsWidget::NativeConstruct()
{
    Super::NativeConstruct();
    const FVector2D Viewport=UWidgetLayoutLibrary::GetViewportSize(this);
    SetAlignmentInViewport(FVector2D(.5,.5)); SetPositionInViewport(Viewport*.5);
    if (auto* Controller=GetOwningPlayer())
    {
        WasCursorVisible=Controller->bShowMouseCursor; Controller->bShowMouseCursor=true;
        FInputModeUIOnly Mode; Mode.SetWidgetToFocus(Presets->TakeWidget()); Controller->SetInputMode(Mode);
    }
}
void UOutpostSettingsWidget::Populate(const UOutpostProfile* Profile)
{
    if (!Profile) return;
    LinkedStorageRange->SetText(FText::FromString(FString::SanitizeFloat(Profile->LinkedStorageRange/100.f)));
    FOutpostProfileSelection Current;
    Current.Pads=Profile->Pads;
    Current.ConstructionBills=Profile->ConstructionBills;
    const auto Saved=FJsonObjectConverter::UStructToJsonObject(Current);
    auto Draft=MakeShared<FJsonObject>();
    if (Saved.IsValid())
        for (const TCHAR* Field:{TEXT("pads"),TEXT("constructionBills")})
            if (const auto* Value=Saved->Values.Find(Field)) Draft->SetField(Field,*Value);
    FString Json;
    FJsonSerializer::Serialize(Draft,TJsonWriterFactory<>::Create(&Json));
    PadRulesEditor->SetText(FText::FromString(Json));
    for (const auto& Entry:Features)
    {
        EOutpostOverride Value=EOutpostOverride::Inherit;
        for (const auto& Rule:Profile->Features) if (Rule.Feature==Entry.Key) Value=Rule.Override;
        Entry.Value->SetSelectedIndex(static_cast<int32>(Value));
    }
    for (const auto& Entry:Inputs)
    {
        EOutpostOverride Value=EOutpostOverride::Inherit;
        for (const auto& Rule:Profile->Inputs) if (Rule.InputId==Entry.Key) Value=Rule.Override;
        Entry.Value->SetSelectedIndex(static_cast<int32>(Value));
    }
}
void UOutpostSettingsWidget::LoadPreset()
{
    const auto* State = AOutpostWorldState::Get(this);
    const auto* Profile = State ? State->FindRegisteredProfile(FName(*Presets->GetSelectedOption())) : nullptr;
    if (Profile)
    {
        Populate(Profile);
        SetResult(TEXT("Preview loaded. Apply to change this world."));
    }
}
void UOutpostSettingsWidget::RestoreBuildingRules()
{
    if (const auto* State=AOutpostWorldState::Get(this))
        Populate(State->GetBuildingProfile());
    SetResult(TEXT("Restored the building rules currently saved in this world."));
}
void UOutpostSettingsWidget::FilterMilestones(const FText& Search)
{
    if (!Milestones) return;
    const auto* Manager=AFGSchematicManager::Get(GetWorld());
    if (!Manager) return;
    TArray<TSubclassOf<UFGSchematic>> Installed;
    Manager->GetAllSchematicsOfType(ESchematicType::EST_Milestone,Installed);
    const FString Query=Search.ToString().TrimStartAndEnd();
    Milestones->ClearOptions();
    MilestoneOptions.Reset();
    for (const auto Schematic:Installed)
    {
        if (!Schematic) continue;
        const auto Path=FSoftObjectPath(Schematic.Get());
        const auto Name=UFGSchematic::GetSchematicDisplayName(Schematic).ToString();
        if (!Query.IsEmpty() && !Name.Contains(Query) && !Path.ToString().Contains(Query)) continue;
        FString Entry=FString::Printf(TEXT("Tier %d | %s"),UFGSchematic::GetTechTier(Schematic),*Name);
        if (MilestoneOptions.Contains(Entry)) Entry+=FString::Printf(TEXT(" (%s)"),*Schematic->GetName());
        MilestoneOptions.Add(Entry,Path);
    }
    TArray<FString> Names;
    MilestoneOptions.GetKeys(Names);
    Names.Sort();
    for (const FString& Name:Names) Milestones->AddOption(Name);
    if (!Names.IsEmpty()) Milestones->SetSelectedIndex(0);
}
void UOutpostSettingsWidget::PreviewTierAssignment()
{
    const auto* Path=MilestoneOptions.Find(Milestones->GetSelectedOption());
    int32 Tier=0;
    if (!Path || !LexTryParseString(Tier,*MilestoneTier->GetText().ToString()) || Tier<0 || Tier>9)
    {
        SetResult(TEXT("Choose an installed milestone and enter a whole-number tier from 0 to 9."));
        return;
    }
    const FString Current=ProgressionEditor->GetText().ToString().TrimStartAndEnd();
    TSharedPtr<FJsonObject> Draft;
    if (Current.IsEmpty() || Current==TEXT("factoryoutpost.vanilla")) Draft=MakeShared<FJsonObject>();
    else if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Current),Draft) || !Draft.IsValid())
    {
        SetResult(TEXT("Load or enter a JSON progression draft before adding a tier change."));
        return;
    }
    const TArray<TSharedPtr<FJsonValue>>* Existing=nullptr;
    TArray<TSharedPtr<FJsonValue>> Assignments;
    if (Draft->TryGetArrayField(TEXT("tiers"),Existing)) Assignments=*Existing;
    const auto Schematic=Path->ToString();
    Assignments.RemoveAll([&](const TSharedPtr<FJsonValue>& Row)
    {
        FString Value;
        return Row->Type==EJson::Object && Row->AsObject()->TryGetStringField(TEXT("schematic"),Value) && Value==Schematic;
    });
    auto Assignment=MakeShared<FJsonObject>();
    Assignment->SetStringField(TEXT("schematic"),Schematic);
    Assignment->SetNumberField(TEXT("tier"),Tier);
    Assignments.Add(MakeShared<FJsonValueObject>(Assignment));
    Draft->SetArrayField(TEXT("tiers"),Assignments);
    FString Result;
    FJsonSerializer::Serialize(Draft.ToSharedRef(),TJsonWriterFactory<>::Create(&Result));
    ProgressionEditor->SetText(FText::FromString(Result));
    SetResult(FString::Printf(TEXT("Draft moves %s to tier %d. Its costs, rewards and prerequisites stay the same until edited separately."),*Milestones->GetSelectedOption(),Tier));
}
void UOutpostSettingsWidget::Apply()
{
    auto* Controller=Cast<AFGPlayerController>(GetOwningPlayer());
    auto* Remote=Controller?Controller->GetRemoteCallObjectOfClass<UOutpostSettingsRemoteCall>():nullptr;
    if (!Remote) {SetResult(TEXT("Waiting for the server connection."));return;}
    TArray<FOutpostFeatureRule> FeatureRules;
    for (const auto& Entry:Features) {FOutpostFeatureRule Rule;Rule.Feature=Entry.Key;Rule.Override=static_cast<EOutpostOverride>(Entry.Value->GetSelectedIndex());FeatureRules.Add(Rule);}
    TArray<FOutpostInputRule> InputRules;
    for (const auto& Entry:Inputs) {FOutpostInputRule Rule;Rule.InputId=Entry.Key;Rule.Override=static_cast<EOutpostOverride>(Entry.Value->GetSelectedIndex());InputRules.Add(Rule);}
    const FString Range=LinkedStorageRange->GetText().ToString().TrimStartAndEnd();
    if (!Range.IsNumeric() || !FMath::IsFinite(FCString::Atod(*Range)) || FCString::Atod(*Range)<=0.)
    {
        SetResult(TEXT("Enter a positive storage range in metres."));
        return;
    }
    SetResult(TEXT("Checking changes…"));
    Remote->ServerApplyBuildingRules(FeatureRules,InputRules,FCString::Atof(*Range),PadRulesEditor->GetText().ToString());
}
void UOutpostSettingsWidget::ApplyProgression()
{
    auto* Controller=Cast<AFGPlayerController>(GetOwningPlayer());
    auto* Remote=Controller?Controller->GetRemoteCallObjectOfClass<UOutpostSettingsRemoteCall>():nullptr;
    if (Remote) Remote->ServerApplyProgression(ProgressionEditor->GetText().ToString());
    else SetResult(TEXT("Waiting for the server connection."));
}

void UOutpostSettingsWidget::SubmitOrder()
{
    auto* Controller=Cast<AFGPlayerController>(GetOwningPlayer());
    auto* Remote=Controller?Controller->GetRemoteCallObjectOfClass<UOutpostSettingsRemoteCall>():nullptr;
    if (Remote) Remote->ServerSubmitOrder(ShipmentId->GetText().ToString());
    else SetResult(TEXT("Waiting for the server connection."));
}

void UOutpostSettingsWidget::SetResult(const FString& Message) {if (Status) Status->SetText(FText::FromString(Message));}
void UOutpostSettingsWidget::Close()
{
    if (auto* Controller=GetOwningPlayer()) {Controller->bShowMouseCursor=WasCursorVisible;Controller->SetInputMode(FInputModeGameOnly());}
    RemoveFromParent();
}
FReply UOutpostSettingsWidget::NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Event)
{
    if (Event.GetKey()==EKeys::Escape || Event.GetKey()==EKeys::Gamepad_FaceButton_Right) {Close();return FReply::Handled();}
    return Super::NativeOnKeyDown(Geometry,Event);
}
