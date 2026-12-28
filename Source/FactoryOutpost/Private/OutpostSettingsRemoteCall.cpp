#include "OutpostSettingsRemoteCall.h"
#include "OutpostDelivery.h"
#include "OutpostCampaignSite.h"
#include "OutpostSettingsWidget.h"
#include "OutpostWorldState.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "FGPlayerState.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Net/UnrealNetwork.h"
#include "FGCharacterPlayer.h"
#include "JsonObjectConverter.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Buildables/FGBuildableStorage.h"
#include "Engine/World.h"
#include "Misc/ConfigCacheIni.h"
#include "Configuration/ConfigManager.h"
#include "Configuration/Properties/ConfigPropertyBool.h"
#include "Engine/GameInstance.h"

UOutpostPhaseOptions::UOutpostPhaseOptions()
{
    ConfigId.ModReference = TEXT("FactoryOutpost");
    DisplayName = NSLOCTEXT("FactoryOutpost", "PhaseOptions", "Factory Outpost");
}

void UOutpostPhaseOptions::Register(UGameInstance* Instance)
{
    auto* Options = GetMutableDefault<UOutpostPhaseOptions>();
    auto* Manager = Instance ? Instance->GetSubsystem<UConfigManager>() : nullptr;
    if (!Manager) return;
    if (!Options->RootSection)
    {
        auto* SectionClass = LoadClass<UConfigPropertySection>(nullptr,
            TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertySection.BP_ConfigPropertySection_C"));
        auto* BoolClass = LoadClass<UConfigPropertyBool>(nullptr,
            TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertyBool.BP_ConfigPropertyBool_C"));
        if (!SectionClass || !BoolClass)
        {
            UE_LOG(LogTemp, Error, TEXT("Factory Outpost phase controls could not load SML settings widgets"));
            return;
        }
        auto* Root = NewObject<UConfigPropertySection>(Options, SectionClass);
        Root->bHidden = false;
        Root->bRequiresWorldReload = false;
        auto* Toggle = NewObject<UConfigPropertyBool>(Root, BoolClass);
        Toggle->bHidden = false;
        Toggle->bRequiresWorldReload = false;
        Toggle->DefaultValue = Toggle->Value = false;
        Toggle->DisplayName = NSLOCTEXT("FactoryOutpost", "PhaseControls", "Enable Rift phase controls");
        Toggle->Tooltip = NSLOCTEXT("FactoryOutpost", "PhaseHelp",
            "Visual preview only. Near the Rift, hold Ctrl with Page Up or Down to change phase, Home to reset, Insert to replay, End to pulse, or F10 for all phases. Disable to restore Project Assembly visuals.");
        Root->SectionProperties.Add(TEXT("PhaseControls"), Toggle);
        Options->RootSection = Root;
    }
    Manager->RegisterModConfiguration(StaticClass());
}

bool UOutpostPhaseOptions::IsEnabled(UWorld* World)
{
    auto* Instance = World ? World->GetGameInstance() : nullptr;
    auto* Manager = Instance ? Instance->GetSubsystem<UConfigManager>() : nullptr;
    const auto* Root = Manager ? Manager->GetConfigurationRootSection(GetDefault<UOutpostPhaseOptions>()->ConfigId) : nullptr;
    const auto* Toggle = Root ? Cast<UConfigPropertyBool>(Root->SectionProperties.FindRef(TEXT("PhaseControls")).Get()) : nullptr;
    return Toggle && Toggle->Value;
}


UOutpostGameInstanceModule::UOutpostGameInstanceModule()
{
    bRootModule=true;
    RemoteCallObjects.Add(UOutpostSettingsRemoteCall::StaticClass());
}

void UOutpostGameInstanceModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
    Super::DispatchLifecycleEvent(Phase);
    if (Phase == ELifecyclePhase::CONSTRUCTION)
    {
        UOutpostPhaseOptions::Register(GetGameInstance());
        if (auto* Bridge=UOutpostPlan::Bridge()) Bridge->Transport(GetGameInstance());
    }
}

void UOutpostSettingsRemoteCall::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UOutpostSettingsRemoteCall,NetworkField);
}
void UOutpostSettingsRemoteCall::ClientOpenSettings_Implementation()
{
    UOutpostSettingsWidget::Open(GetOwnerPlayerController());
}
void UOutpostSettingsRemoteCall::ClientSettingsResult_Implementation(const FString& Message)
{
    TArray<UUserWidget*> Widgets;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this,Widgets,UOutpostSettingsWidget::StaticClass(),false);
    for (auto* Widget:Widgets) if (Widget->GetOwningPlayer()==GetOwnerPlayerController())
        CastChecked<UOutpostSettingsWidget>(Widget)->SetResult(Message);
}
bool UOutpostSettingsRemoteCall::CanEditWorld() const
{
    const auto* Controller=GetOwnerPlayerController();
    const auto* PlayerState=Controller?Controller->GetPlayerState<AFGPlayerState>():nullptr;
    return Controller && (Controller->IsLocalController() || (PlayerState && PlayerState->IsServerAdmin()));
}

void UOutpostSettingsRemoteCall::ServerApplyProgression_Implementation(const FString& Definition)
{
    auto* State=AOutpostWorldState::Get(this);
    if (!CanEditWorld() || !State || Definition.Len()>32768)
    {
        ClientSettingsResult(TEXT("Progression settings require the host or a server administrator and a valid definition."));
        return;
    }
    const FString Text=Definition.TrimStartAndEnd();
    TArray<FString> Errors;
    bool Applied=false;
    if (Text.StartsWith(TEXT("{")))
    {
        FOutpostProfileSelection Parsed;
        if (!FJsonObjectConverter::JsonObjectStringToUStruct(Text,&Parsed))
        {
            ClientSettingsResult(TEXT("Invalid progression JSON."));
            return;
        }
        Applied=State->ApplyProgressionDefinition(Parsed,Errors);
    }
    else if (!Text.IsEmpty() && Text.Len()<=128)
        Applied=State->ApplyProgressionProfile(FName(*Text,FNAME_Find),Errors);
    else
        Errors.Add(TEXT("Enter a progression profile ID or a JSON definition."));
    ClientSettingsResult(Applied?TEXT("Progression settings applied. Reopen the HUB menu to see tier changes."):FString::Join(Errors,TEXT("\n")));
}

void UOutpostSettingsRemoteCall::ServerSubmitOrder_Implementation(const FString& OrderId)
{
    auto* State=AOutpostWorldState::Get(this);
    auto* Controller=GetOwnerPlayerController();
    auto* Player=Controller?Cast<AFGCharacterPlayer>(Controller->GetPawn()):nullptr;
    const FString Id=OrderId.TrimStartAndEnd();
    if (!State || !Player || Id.IsEmpty() || Id.Len()>128)
    {
        ClientSettingsResult(TEXT("Enter a shipment ID while playing in the world."));
        return;
    }
    TArray<FString> Errors;
    const bool Paid=State->SubmitOrder(FName(*Id,FNAME_Find),Player,Errors);
    ClientSettingsResult(Paid?TEXT("Shipment delivered."):FString::Join(Errors,TEXT("\n")));
}

void UOutpostSettingsRemoteCall::ServerApplyBuildingRules_Implementation(const TArray<FOutpostFeatureRule>& Features,const TArray<FOutpostInputRule>& Inputs,float LinkRangeMetres,const FString& PadDefinition)
{
    if (!CanEditWorld())
    { ClientSettingsResult(TEXT("Only the host or a server administrator can change world settings.")); return; }
    auto* State=AOutpostWorldState::Get(this);
    if (!State || Features.Num()>static_cast<int32>(EOutpostFeature::SharedDockMarker)+1 || Inputs.Num()>6 || PadDefinition.Len()>8192)
    { ClientSettingsResult(TEXT("World settings are unavailable.")); return; }
    auto* Profile=State->GetBuildingSelection().Materialize(State);
    Profile->Id=FName(*FString::Printf(TEXT("factoryoutpost.custom.%s"),*FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    FOutpostProfileSelection Draft;
    if (!FJsonObjectConverter::JsonObjectStringToUStruct(PadDefinition,&Draft) || Draft.Pads.Num()>12)
    {
        ClientSettingsResult(TEXT("Enter valid pad settings with up to twelve rules."));
        return;
    }
    Profile->Features=Features; Profile->Inputs=Inputs; Profile->Pads=MoveTemp(Draft.Pads); Profile->ConstructionBills=MoveTemp(Draft.ConstructionBills);
    Profile->LinkedStorageRange=LinkRangeMetres*100.f;
    TArray<FString> Errors;
    const bool Applied=State->RegisterProfile(TEXT("factoryoutpost"),Profile,Errors)
        && State->ApplyBuildingProfile(Profile->Id,Errors);
    ClientSettingsResult(Applied?TEXT("Building settings applied and retained with this world."):FString::Join(Errors,TEXT("\n")));
}

AOutpostSettingsCommand::AOutpostSettingsCommand()
{
    CommandName=TEXT("outpost");
    Usage=NSLOCTEXT("FactoryOutpost","CommandUsage","/outpost for building and progression profiles, /outpost settings for Factory settings");
    bOnlyUsableByPlayer=true;
}
EExecutionStatus AOutpostSettingsCommand::ExecuteCommand_Implementation(UCommandSender* Sender,const TArray<FString>& Arguments,const FString& Label)
{
    auto* Controller=Sender?Sender->GetPlayer():nullptr;
    if (Controller && Arguments.Num() == 1 && Arguments[0] == TEXT("settings") && UOutpostPlan::Bridge())
    {
        UOutpostPlan::Bridge()->Open(Controller);
        return EExecutionStatus::COMPLETED;
    }
    if (Controller && Arguments.Num()>=1 && Arguments[0]==TEXT("mode"))
    {
        const auto* Coordinator=Controller->GetWorld()->GetSubsystem<UOutpostPlan>();
        const auto* Plan=Coordinator?Coordinator->GetPlan():nullptr;
        if (Arguments.Num()==1)
        {
            const FString Effective=!Plan?TEXT("unavailable"):Plan->Stamp.Campaign.IsNone()?TEXT("Vanilla"):Plan->Stamp.Campaign.ToString();
            FString Next=TEXT("Vanilla");
            if (GConfig) GConfig->GetString(UOutpostPlan::StartupSection(),TEXT("Campaign"),Next,GGameIni);
            Sender->SendChatMessage(FString::Printf(TEXT("Effective mode %s. Saved startup preference %s. Plan API %d. Use /outpost mode <provider ID or Vanilla> and restart in a matching save profile. Launch flags take precedence."),
                *Effective,*Next,UOutpostPlan::ContractVersion));
            return EExecutionStatus::COMPLETED;
        }
        const auto* Player=Controller->GetPlayerState<AFGPlayerState>();
        if (Arguments.Num()!=2 || !Controller->HasAuthority() ||
            (!Controller->IsLocalController()&&!(Player&&Player->IsServerAdmin())) || !GConfig) return EExecutionStatus::UNCOMPLETED;
        const FString& Name=Arguments[1];
        if (Name.IsEmpty()||Name.Len()>96) return EExecutionStatus::UNCOMPLETED;
        for (TCHAR Letter : Name) if (!FChar::IsAlnum(Letter)&&Letter!=TEXT('.')&&Letter!=TEXT('-')&&Letter!=TEXT('_'))
            return EExecutionStatus::UNCOMPLETED;
        if (!Name.Equals(TEXT("Vanilla"),ESearchCase::IgnoreCase)&&(!Coordinator||!Coordinator->KnowsCampaign(FName(*Name))))
        {
            Sender->SendChatMessage(TEXT("That campaign has no installed provider."));
            return EExecutionStatus::UNCOMPLETED;
        }
        GConfig->SetString(UOutpostPlan::StartupSection(),TEXT("Campaign"),*Name,GGameIni);
        GConfig->Flush(false,GGameIni);
        Sender->SendChatMessage(TEXT("Startup preference saved. Restart with a matching isolated save. Current progression is unchanged."));
        return EExecutionStatus::COMPLETED;
    }
    if (UOutpostCampaignSite::HasRecipeProvider(Controller)) return EExecutionStatus::UNCOMPLETED;
    auto* Remote=Controller?Controller->GetRemoteCallObjectOfClass<UOutpostSettingsRemoteCall>():nullptr;
    if (!Remote) return EExecutionStatus::UNCOMPLETED;
    if (Arguments.Num()==1 && (Arguments[0]==TEXT("review-adoption") || Arguments[0]==TEXT("adopt")))
    {
        const auto* PlayerState=Controller->GetPlayerState<AFGPlayerState>();
        if (!Controller->IsLocalController() && !(PlayerState && PlayerState->IsServerAdmin()))
        {
            Sender->SendChatMessage(TEXT("Only the host or a server administrator can adopt a building."));
            return EExecutionStatus::UNCOMPLETED;
        }
        if (!Controller->GetPawn()) return EExecutionStatus::UNCOMPLETED;
        FVector Eye;
        FRotator View;
        Controller->GetPlayerViewPoint(Eye,View);
        FHitResult Hit;
        Controller->GetWorld()->LineTraceSingleByChannel(Hit,Eye,Eye+View.Vector()*6000.,ECC_Visibility,
            FCollisionQueryParams(SCENE_QUERY_STAT(OutpostAdoptBuilding),false,Controller->GetPawn()));
        auto* State=AOutpostWorldState::Get(Controller);
        if (!State) return EExecutionStatus::UNCOMPLETED;
        TArray<FString> Errors;
        const bool Preview=Arguments[0]==TEXT("review-adoption");
        if (!State->AdoptVanillaBuilding(Cast<AFGBuildable>(Hit.GetActor()),Preview,Errors))
        {
            Sender->SendChatMessage(FString::Join(Errors,TEXT(" ")));
            return EExecutionStatus::UNCOMPLETED;
        }
        Sender->SendChatMessage(Preview?TEXT("The site passed the current checks. Aim at it and use /outpost adopt to convert it in place."):
            TEXT("Site adopted. Its native actor, construction recipe and progression are retained."));
        return EExecutionStatus::COMPLETED;
    }
    if (Arguments.Num()==1 && (Arguments[0]==TEXT("link") || Arguments[0]==TEXT("unlink")))
    {
        const auto* PlayerState=Controller->GetPlayerState<AFGPlayerState>();
        if (!Controller->IsLocalController() && !(PlayerState && PlayerState->IsServerAdmin()))
        {
            Sender->SendChatMessage(TEXT("Only the host or a server administrator can change storage links."));
            return EExecutionStatus::UNCOMPLETED;
        }
        auto* State=AOutpostWorldState::Get(Controller);
        if (!State || !Controller->GetPawn()) return EExecutionStatus::UNCOMPLETED;
        const auto* Profile=State->GetBuildingProfile();
        if (!Profile) return EExecutionStatus::UNCOMPLETED;
        const bool Link=Arguments[0]==TEXT("link");
        AFGBuildableStorage* Storage=nullptr;
        if (Link)
        {
            Storage=FOutpostDelivery::TargetStorage(Controller);
            if (!Storage)
            {
                Sender->SendChatMessage(TEXT("Aim at a nearby storage container."));
                return EExecutionStatus::UNCOMPLETED;
            }
        }
        FGuid Nearest;
        double Distance=FMath::Square(FMath::Max(Profile->LinkedStorageRange,1800.f));
        const FVector Origin=Storage?Storage->GetActorLocation():Controller->GetPawnLocation();
        for (const auto& Site : State->GetSites())
            if (IsValid(Site.Rift))
            {
                const double Candidate=FVector::DistSquared(Origin,Site.Rift->GetActorLocation());
                if (Candidate<Distance)
                {
                    Nearest=Site.Id;
                    Distance=Candidate;
                }
            }
        TArray<FString> Errors;
        if (!State->SetLinkedStorage(Nearest,Storage,Errors))
        {
            Sender->SendChatMessage(FString::Join(Errors,TEXT(" ")));
            return EExecutionStatus::UNCOMPLETED;
        }
        Sender->SendChatMessage(Link?TEXT("Storage linked to the nearest Rift."):TEXT("Rift storage unlinked."));
        return EExecutionStatus::COMPLETED;
    }
    Remote->ClientOpenSettings();
    return EExecutionStatus::COMPLETED;
}
