#include "OutpostWorldSubsystem.h"
#include "OutpostWorldState.h"
#include "OutpostHullComponent.h"
#include "OutpostDeckGeometry.h"
#include "OutpostProvider.h"
#include "OutpostProviderRegistry.h"
#include "OutpostCampaignSite.h"
#include "OutpostCampaignFoundation.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Buildables/FGBuildableHubTerminal.h"
#include "FGFactoryConnectionComponent.h"
#include "FGGamePhaseManager.h"
#include "FGGamePhase.h"
#include "FGGameState.h"
#include "FGProjectAssembly.h"
#include "FGSchematicManager.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "OutpostProfile.h"
#include "OutpostLayoutLibrary.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Hologram/FGHologram.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "OutpostFacilityLibrary.h"
#include "OutpostInputLibrary.h"
#include "OutpostDisplay.h"
#include "OutpostCarrierComponent.h"
#include "OutpostRiftHologram.h"
#include "OutpostWorldState.h"
#include "OutpostProbeChecks.h"
#include "FGSaveSession.h"
#include "FGSaveSystem.h"
#include "FGRecipe.h"
#include "FGRecipeManager.h"
#include "Resources/FGBuildingDescriptor.h"
#include "ModLoading/PluginModuleLoader.h"
#include "Interfaces/IPluginManager.h"
#include "Camera/CameraActor.h"
#include "UnrealClient.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableCalendar.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/Texture2D.h"
#include "FGConstructDisqualifier.h"
#include "FGGameMode.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "OutpostSettingsRemoteCall.h"
#include "FGPlayerController.h"
#include "FGGameUserSettings.h"
#include "OutpostSettingsWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogFactoryOutpost, Log, All);

static const FObjectPropertyBase* OutpostIconProperty(const TCHAR* Property)
{
    return FindFProperty<FObjectPropertyBase>(UFGItemDescriptor::StaticClass(), Property);
}

static bool BuildNativeBeltFeeds(UWorld* World, AFGBuildableSpaceElevator* Elevator,
    const TInlineComponentArray<UFGFactoryConnectionComponent*>& Ports, UClass* Item,
    int32 AmountEach, TArray<TWeakObjectPtr<AActor>>& Sources)
{
    auto* Factory = AFGBuildableSubsystem::Get(World);
    auto* StorageClass = LoadClass<AFGBuildableStorage>(nullptr,
        TEXT("/Game/FactoryGame/Buildable/Factory/StorageContainerMk1/Build_StorageContainerMk1.Build_StorageContainerMk1_C"));
    auto* BeltClass = LoadClass<AFGBuildableConveyorBelt>(nullptr,
        TEXT("/Game/FactoryGame/Buildable/Factory/ConveyorBeltMk1/Build_ConveyorBeltMk1.Build_ConveyorBeltMk1_C"));
    if (!Factory || !StorageClass || !BeltClass || Ports.Num() != 6) return false;
    for (int32 I = 0; I < Ports.Num(); ++I)
    {
        const FVector End = Ports[I]->GetConnectorLocation();
        const FVector Upstream = End + Ports[I]->GetConnectorNormal() * (1200.f + 1000.f * I);
        const FTransform StoragePose(Upstream);
        auto* Storage = Cast<AFGBuildableStorage>(Factory->BeginSpawnBuildable(StorageClass, StoragePose));
        if (!Storage) return false;
        Storage->FinishSpawning(StoragePose);
        TInlineComponentArray<UFGFactoryConnectionComponent*> Connections(Storage);
        UFGFactoryConnectionComponent* Output = nullptr;
        for (auto* Connection : Connections)
            if (Connection->GetDirection() == EFactoryConnectionDirection::FCD_OUTPUT) { Output = Connection; break; }
        if (!Output || !Storage->GetStorageInventory()) return false;
        const FVector Start = Output->GetConnectorLocation();
        const FTransform BeltPose(Start);
        auto* Belt = Cast<AFGBuildableConveyorBelt>(Factory->BeginSpawnBuildable(BeltClass, BeltPose));
        if (!Belt) return false;
        const FVector Delta = End - Start;
        *Belt->GetMutableSplinePointData() = {FSplinePointData(FVector::ZeroVector, Delta), FSplinePointData(Delta, Delta)};
        Belt->FinishSpawning(BeltPose);
        if (!Belt->GetConnection0() || !Belt->GetConnection1()) return false;
        Belt->GetConnection0()->SetDirection(EFactoryConnectionDirection::FCD_INPUT);
        Belt->GetConnection1()->SetDirection(EFactoryConnectionDirection::FCD_OUTPUT);
        Output->SetConnection(Belt->GetConnection0());
        Belt->GetConnection1()->SetConnection(Ports[I]);
        if (Storage->GetStorageInventory()->AddStack(FInventoryStack(AmountEach, Item), true) != AmountEach) return false;
        Sources.Add(Storage);
        UE_LOG(LogFactoryOutpost, Display, TEXT("Belt feed %d connected=%d length=%.1f speed=%.1f items=%d"),
            I+1, Ports[I]->IsConnected(), Belt->GetLength(), Belt->GetSpeed(), AmountEach);
    }
    return true;
}

void UOutpostWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    FString ProbeRegion;
    if (FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostProbe"))
        && FPluginModuleLoader::IsMainMenuWorld(&InWorld)
        && FParse::Value(FCommandLine::Get(),TEXT("FactoryOutpostStartRegion="),ProbeRegion))
    {
        const TArray<FString> Regions={TEXT("Grass Fields"),TEXT("Rocky Desert"),TEXT("Northern Forest"),TEXT("DuneDesert")};
        if (Regions.Contains(ProbeRegion))
            InWorld.GetTimerManager().SetTimer(ProbeTravelTimer,FTimerDelegate::CreateWeakLambda(this,[this,ProbeRegion]()
            {
                const int32 Skip=FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostOnboarding"))?0:1;
                const FString Options=FString::Printf(TEXT("sessionName=OutpostNativeControl?startloc=%s%s"),*ProbeRegion,Skip?TEXT("?skipOnboarding=1"):TEXT(""));
                UGameplayStatics::OpenLevel(this,TEXT("/Game/FactoryGame/Map/GameLevel01/Persistent_Level"),true,Options);
            }),1.f,false);
    }
    if (FPluginModuleLoader::ShouldLoadModulesForWorld(&InWorld)
        && !FPluginModuleLoader::IsMainMenuWorld(&InWorld)
        && !FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostNativeControl")))
    {
        if (InWorld.GetNetMode()!=NM_DedicatedServer)
            InWorld.GetTimerManager().SetTimer(HudBindTimer,this,&UOutpostWorldSubsystem::BindMilestoneHud,2.f,true,.2f);
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostProbe")))
    {
        if (InWorld.GetNetMode()==NM_DedicatedServer && FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostNativeFixture")))
            if (auto* Settings=UFGGameUserSettings::GetFGGameUserSettings())
            {
                TMap<FString,TObjectPtr<UFGUserSettingApplyType>> Options;
                Settings->GetAllUserSettingsMap(Options);
                if (Options.Contains(TEXT("FG.DSAutoPause")))
                {
                    Settings->SetBoolOptionValue(TEXT("FG.DSAutoPause"),false); Settings->ApplyChanges();
                    UE_LOG(LogFactoryOutpost,Display,TEXT("Private server fixture auto-pause=%d"),Settings->GetBoolOptionValue(TEXT("FG.DSAutoPause")));
                }
            }
        // Runs on server and clients, independent of local input.
        InWorld.GetTimerManager().SetTimer(ProbeTimer,
            FTimerDelegate::CreateWeakLambda(this, [this]() { CaptureNativeBuildings(); }), 15.f, true);
        UE_LOG(LogFactoryOutpost, Display, TEXT("Native ownership probe enabled."));
    }
}

void UOutpostWorldSubsystem::Deinitialize()
{
    ReleaseMilestoneHud();
    if (auto* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(ProbeTimer);
        World->GetTimerManager().ClearTimer(ProbeTravelTimer);
    }
    if (const auto* Field=FindFProperty<FClassProperty>(UFGBuildingDescriptor::StaticClass(),TEXT("mBuildableClass")))
        for (int32 I=0;I<ReplacedDescriptors.Num();++I)
            if (auto* Defaults=ReplacedDescriptors[I]->GetDefaultObject())
                if (Field->GetObjectPropertyValue_InContainer(Defaults)==ReplacementBuildClasses[I])
                    Field->SetObjectPropertyValue_InContainer(Defaults,OriginalBuildClasses[I]);
    for (const auto& Entry : DescriptorPresentation)
    {
        auto* Descriptor = Entry.Descriptor.Get();
        if (!IsValid(Descriptor)) continue;
        if (Descriptor->mDisplayName.IdenticalTo(Entry.AppliedName)) Descriptor->mDisplayName = Entry.PreviousName;
        if (Descriptor->mDescription.IdenticalTo(Entry.AppliedDescription)) Descriptor->mDescription = Entry.PreviousDescription;
        const auto RestoreIcon = [&](const TCHAR* Field, UTexture2D* Original)
        {
            if (const auto* Icon = OutpostIconProperty(Field);
                Icon && Icon->GetObjectPropertyValue_InContainer(Descriptor) == Entry.AppliedIcon)
                Icon->SetObjectPropertyValue_InContainer(Descriptor, Original);
        };
        RestoreIcon(TEXT("mSmallIcon"), Entry.PreviousSmall);
        RestoreIcon(TEXT("mPersistentBigIcon"), Entry.PreviousBig);
    }
    DescriptorPresentation.Reset();
    Super::Deinitialize();
}

bool UOutpostWorldSubsystem::InstallNativeBuildingReplacements()
{
    if (!ReplacedDescriptors.IsEmpty()) return true;
    if (FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostNativeControl"))
        || FPluginModuleLoader::IsMainMenuWorld(GetWorld()) || !FPluginModuleLoader::ShouldLoadModulesForWorld(GetWorld())) return true;
    const auto* State=AOutpostWorldState::Get(this);
    if (!State||!State->SupportsWorldPlan()||UOutpostCampaignSite::HasRecipeProvider(this)) return false;
    if (!AOutpostDisplay::HasRigSource())
    {
        UE_LOG(LogFactoryOutpost,Warning,TEXT("Standalone rig unavailable; native building descriptors retained."));
        return false;
    }
    const TCHAR* Recipes[]={
        TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_TradingPost.Recipe_TradingPost_C"),
        TEXT("/Game/FactoryGame/Recipes/Buildings/TowTruck/Recipe_SpaceElevator.Recipe_SpaceElevator_C")};
    const TCHAR* Classes[]={
        TEXT("/FactoryOutpost/Buildings/Build_Outpost.Build_Outpost_C"),
        TEXT("/FactoryOutpost/Buildings/Build_Rift.Build_Rift_C")};
    UClass* Descriptors[2]={}; UClass* Originals[2]={}; UClass* Replacements[2]={};
    const auto* Field=FindFProperty<FClassProperty>(UFGBuildingDescriptor::StaticClass(),TEXT("mBuildableClass"));
    if (!Field) return false;
    for (int32 I=0;I<2;++I)
    {
        auto* Recipe=LoadClass<UFGRecipe>(nullptr,Recipes[I]);
        Replacements[I]=LoadClass<AFGBuildable>(nullptr,Classes[I]);
        if (!Recipe || !Replacements[I]) return false;
        const auto Products=UFGRecipe::GetProducts(Recipe);
        if (Products.Num()!=1 || !Products[0].ItemClass || !Products[0].ItemClass->IsChildOf(UFGBuildingDescriptor::StaticClass())) return false;
        Descriptors[I]=Products[0].ItemClass.Get();
        Originals[I]=Cast<UClass>(Field->GetObjectPropertyValue_InContainer(Descriptors[I]->GetDefaultObject()));
        // Reject another replacement owner rather than choosing by load order.
        if (!Originals[I] || Replacements[I]->GetSuperClass()!=Originals[I])
        {
            UE_LOG(LogFactoryOutpost,Error,TEXT("Building descriptor already has another replacement: %s"),*GetPathNameSafe(Originals[I]));
            return false;
        }
    }
    // The Rift alone gets the centre socket. Keep the original elevator recipe, native
    // product, costs and unlock requirements for both independent and docked builds.
    Replacements[1]->GetDefaultObject<AFGBuildableSpaceElevator>()->mHologramClass = AOutpostRiftHologram::StaticClass();
    for (int32 I=0;I<2;++I)
    {
        ReplacedDescriptors.Add(Descriptors[I]); OriginalBuildClasses.Add(Originals[I]); ReplacementBuildClasses.Add(Replacements[I]);
        Field->SetObjectPropertyValue_InContainer(Descriptors[I]->GetDefaultObject(),Replacements[I]);
        auto& Presentation = DescriptorPresentation.AddDefaulted_GetRef();
        auto* Descriptor = Descriptors[I]->GetDefaultObject<UFGBuildingDescriptor>();
        Presentation.Descriptor = Descriptor;
        Presentation.PreviousName = Descriptor->mDisplayName;
        Presentation.PreviousDescription = Descriptor->mDescription;
        const bool Hub = I == 0;
        Presentation.AppliedName = Hub ? NSLOCTEXT("FactoryOutpost", "BuildOutpost", "Outpost")
                                       : NSLOCTEXT("FactoryOutpost", "BuildRift", "Rift");
        Presentation.AppliedDescription = Hub
            ? NSLOCTEXT("FactoryOutpost", "BuildOutpostHelp", "The HUB with workshop docks and native milestone services.")
            : NSLOCTEXT("FactoryOutpost", "BuildRiftHelp", "The Space Elevator with six conveyor inputs and a site mounting option.");
        Descriptor->mDisplayName = Presentation.AppliedName;
        Descriptor->mDescription = Presentation.AppliedDescription;
        auto* Buildable = Replacements[I]->GetDefaultObject<AFGBuildable>();
        if (const auto* Name = FindFProperty<FTextProperty>(AFGBuildable::StaticClass(), TEXT("mDisplayName")))
            Name->SetPropertyValue_InContainer(Buildable, Presentation.AppliedName);
        if (const auto* Description = FindFProperty<FTextProperty>(AFGBuildable::StaticClass(), TEXT("mDescription")))
            Description->SetPropertyValue_InContainer(Buildable, Presentation.AppliedDescription);
        if (!IsRunningDedicatedServer())
            Presentation.AppliedIcon = LoadObject<UTexture2D>(nullptr, Hub ? TEXT("/FactoryOutpost/Icons/Outpost.Outpost")
                                                                         : TEXT("/FactoryOutpost/Icons/Rift.Rift"));
        if (!Presentation.AppliedIcon) continue;
        if (const auto* Small = OutpostIconProperty(TEXT("mSmallIcon")))
        {
            Presentation.PreviousSmall = Cast<UTexture2D>(Small->GetObjectPropertyValue_InContainer(Descriptor));
            Small->SetObjectPropertyValue_InContainer(Descriptor, Presentation.AppliedIcon);
        }
        if (const auto* Big = OutpostIconProperty(TEXT("mPersistentBigIcon")))
        {
            Presentation.PreviousBig = Cast<UTexture2D>(Big->GetObjectPropertyValue_InContainer(Descriptor));
            Big->SetObjectPropertyValue_InContainer(Descriptor, Presentation.AppliedIcon);
        }
    }
    // Retain the original recipe and item descriptor identities, costs and unlocks.
    UE_LOG(LogFactoryOutpost,Display,TEXT("Native HUB and elevator descriptors now construct Outpost/Rift; recipe identities retained."));
    return true;
}

FString UOutpostWorldSubsystem::CaptureNativeBuildings()
{
    auto* World = GetWorld();
    if (!World) return FString();
    const bool TerrainCheck=FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostTerrainCheck"))
        && FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostGroundFixture"))
        && FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("HWPlayQA"));
    const bool CampaignTerrain=TerrainCheck && FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostCampaignGroundFixture"));
    if (!PendingHolograms.IsEmpty())
    {
        auto* Factory = AFGBuildableSubsystem::Get(World);
        for (const auto& Pending : PendingHolograms)
        {
            auto* Hologram = Cast<AFGHologram>(Pending.Get());
            if (!Hologram || !Factory) continue;
            FHitResult Placement;
            const FVector Position=Hologram->GetActorLocation();
            World->LineTraceSingleByChannel(Placement,Position+FVector(0,0,50000.),
                Position-FVector(0,0,50000.),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(OutpostFixturePlacement),false,Hologram));
            if (!FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostGroundFixture")))
            {
                Placement.ImpactPoint=Position; Placement.Location=Position;
                Placement.ImpactNormal=FVector::UpVector; Placement.Normal=FVector::UpVector;
                Placement.bBlockingHit=true;
            }
            Hologram->ResetConstructDisqualifiers();
            Hologram->UpdateHologramPlacement(Placement);
            auto Check=MakeShared<FJsonObject>();
            Check->SetStringField(TEXT("class"),GetPathNameSafe(Hologram->GetBuildClass()));
            auto* PlayerController=World->GetFirstPlayerController();
            auto* Player=PlayerController?Cast<AFGCharacterPlayer>(PlayerController->GetPawn()):nullptr;
            auto* Inventory=Player?Player->GetInventory():ProbeInventory.Get();
            if (!Inventory && World->GetNetMode()==NM_DedicatedServer)
                if (auto* State=AOutpostWorldState::Get(World))
                {
                    ProbeInventory=NewObject<UFGInventoryComponent>(State,NAME_None,RF_Transient);
                    State->AddInstanceComponent(ProbeInventory); ProbeInventory->RegisterComponent(); ProbeInventory->Resize(64);
                    Inventory=ProbeInventory;
                }
            bool Funded=Inventory!=nullptr;
            for (const auto& Cost:Hologram->GetCost(true))
                if (Inventory)
                {
                    const int32 Missing=FMath::Max(0,Cost.Amount-Inventory->GetNumItems(Cost.ItemClass));
                    Funded &= Inventory->AddStack(FInventoryStack(Missing,Cost.ItemClass),true)==Missing;
                }
            if (Inventory) Hologram->ValidatePlacementAndCost(Inventory);
            const FVector PreviewLocation=Hologram->GetActorLocation();
            Check->SetBoolField(TEXT("funded"),Funded);
            Check->SetBoolField(TEXT("canConstruct"),Hologram->CanConstruct());
            TArray<TSubclassOf<UFGConstructDisqualifier>> Disqualifiers;
            Hologram->GetConstructDisqualifiers(Disqualifiers);
            TArray<TSharedPtr<FJsonValue>> Reasons;
            for (const auto& Reason:Disqualifiers) Reasons.Add(MakeShared<FJsonValueString>(GetPathNameSafe(Reason)));
            Check->SetArrayField(TEXT("disqualifiers"),Reasons);
            PlacementChecks.Add(MakeShared<FJsonValueObject>(Check));
            UE_LOG(LogFactoryOutpost,Display,TEXT("Placement validation %s funded=%d canConstruct=%d reasons=%d"),
                *GetPathNameSafe(Hologram->GetBuildClass()),Funded,Hologram->CanConstruct(),Disqualifiers.Num());
            FNetConstructionID Construction;
            Factory->GetNewNetConstructionID(Construction);
            TArray<AActor*> Children;
            AActor* Built = !TerrainCheck || Hologram->CanConstruct() ? Hologram->Construct(Children, Construction) : nullptr;
            if (TerrainCheck)
            {
                Check->SetStringField(TEXT("terrainHit"),Placement.ImpactPoint.ToString());
                Check->SetStringField(TEXT("previewLocation"),PreviewLocation.ToString());
                Check->SetStringField(TEXT("builtLocation"),Built?Built->GetActorLocation().ToString():TEXT("None"));
                Check->SetBoolField(TEXT("previewMatchesBuilt"),Built&&Built->GetActorLocation().Equals(PreviewLocation,1.));
                const bool Platform = Built && (Cast<AFGBuildableTradingPost>(Built)||Cast<AOutpostCampaignFoundation>(Built));
                if (Platform)
                    Check->SetBoolField(TEXT("deckAboveTerrain"),UOutpostLayoutLibrary::FitPlatformToTerrain(*Built,nullptr,false));
            }
            UE_LOG(LogFactoryOutpost, Display, TEXT("Native fixture built=%s children=%d"),
                *GetPathNameSafe(Built), Children.Num());
            Hologram->Destroy();
        }
        PendingHolograms.Reset();
        return FString();
    }
    if (!FixtureAttempted && FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostNativeFixture"))
        && World->GetNetMode() != NM_Client)
    {
        FixtureAttempted = true;
        // Explicit fixture flag only. Refuse to add structures to a world that already has either.
        bool Empty = true;
        for (TActorIterator<AActor> It(World); It; ++It)
            if (Cast<AFGBuildableTradingPost>(*It) || Cast<AFGBuildableSpaceElevator>(*It)) Empty = false;
        auto* Controller = World->GetFirstPlayerController();
        APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
        auto* Factory = AFGBuildableSubsystem::Get(World);
        if (Empty && (Pawn || World->GetNetMode()==NM_DedicatedServer) && Factory)
        {
            const bool CarrierFixture = FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostCarrierFixture"));
            FVector Origin=Pawn?Pawn->GetActorLocation():FVector(-1519.614,-127691.422,12532.066);
            FString OriginOverride;
            if (FParse::Value(FCommandLine::Get(),TEXT("FactoryOutpostFixtureOrigin="),OriginOverride)
                && !Origin.InitFromString(OriginOverride))
            { UE_LOG(LogFactoryOutpost,Error,TEXT("Invalid fixture origin.")); return FString(); }
            const TCHAR* NativeRecipes[] = {
                TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_TradingPost.Recipe_TradingPost_C"),
                TEXT("/Game/FactoryGame/Recipes/Buildings/TowTruck/Recipe_SpaceElevator.Recipe_SpaceElevator_C") };
            const int32 BuildingCount=CampaignTerrain||FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostHubFixture"))?1:2;
            for (int32 I = 0; I < BuildingCount; ++I)
            {
                FString FixtureRecipe;
                if (CampaignTerrain && !FParse::Value(FCommandLine::Get(),TEXT("FactoryOutpostFixtureRecipe="),FixtureRecipe))
                {
                    UE_LOG(LogFactoryOutpost,Warning,TEXT("Supply the selected provider's fixture recipe class."));
                    return FString();
                }
                UClass* Recipe=LoadClass<UFGRecipe>(nullptr,CampaignTerrain?*FixtureRecipe:NativeRecipes[I]);
                if (!Recipe) continue;
                FVector Position = Origin + FVector(3000.f + I * 15000.f, 0.f, 0.f);
                if (CarrierFixture && !FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostGroundFixture")))
                    Position.Z += 2500.; // Clear terrain for this model/ownership fixture.
                AActor* HologramOwner=Pawn?static_cast<AActor*>(Pawn):AOutpostWorldState::Get(World);
                AFGHologram* Hologram = AFGHologram::SpawnHologramFromRecipe(Recipe, HologramOwner, Position, Pawn);
                if (!Hologram) continue;
                Hologram->SetActorLocation(Position);
                // Native Blueprint mesh loading configures the child holograms asynchronously.
                // Let it finish before construction, as it would during an ordinary preview.
                PendingHolograms.Add(Hologram);
            }
            // Give native BeginPlay and child visibility a full interval before capturing.
            return FString();
        }
        UE_LOG(LogFactoryOutpost, Warning, TEXT("Native fixture refused: empty=%d pawn=%d factory=%d"),
            Empty, Pawn != nullptr, Factory != nullptr);
    }
    auto Report = MakeShared<FJsonObject>();
    Report->SetStringField(TEXT("world"), World->GetName());
    Report->SetNumberField(TEXT("netMode"), int32(World->GetNetMode()));
    Report->SetStringField(TEXT("profileFingerprint"),UOutpostProviderLibrary::ActiveFingerprint(this));
    TArray<TSharedPtr<FJsonValue>> Hulls;
    if (const auto* State=AOutpostWorldState::Get(this))
        for (const auto& Site:State->GetSites())
        {
            AActor* Actor=Site.Foundation?static_cast<AActor*>(Site.Foundation.Get()):static_cast<AActor*>(Site.Rift.Get());
            if (!IsValid(Actor)) continue;
            const auto S=Site.Foundation?Site.Foundation->SharedSite->GetSettlement():Site.Visual.Settlement;
            auto Hull=MakeShared<FJsonObject>();
            Hull->SetStringField(TEXT("site"),Site.Id.ToString());
            Hull->SetNumberField(TEXT("pose"),S.Installed);
            Hull->SetNumberField(TEXT("revision"),S.Revision);
            Hull->SetNumberField(TEXT("pending"),S.Pending);
            Hull->SetStringField(TEXT("blocker"),S.Obstruction);
            TInlineComponentArray<UOutpostHullComponent*> Bodies(Actor);
            Hull->SetNumberField(TEXT("bodies"),Bodies.Num());
            const FTransform Deck=OutpostDeckFrame(*Actor);
            auto Trace=[&](FVector From,FVector To)
            {
                for (auto* Body:Bodies)
                {
                    FHitResult Hit;
                    if (Body->LineTraceComponent(Hit,Deck.TransformPosition(From),Deck.TransformPosition(To),
                        FCollisionQueryParams(SCENE_QUERY_STAT(OutpostProbeHull),false))) return true;
                }
                return false;
            };
            Hull->SetBoolField(TEXT("drum"),Trace(FVector(900,0,100),FVector(0,0,100)));
            Hull->SetBoolField(TEXT("boreBlocked"),Trace(FVector(0,0,15000),FVector(0,0,40)));
            Hull->SetBoolField(TEXT("crownGapBlocked"),Trace(FVector(2300,0,19000),FVector(0,0,19000)));
            Hull->SetBoolField(TEXT("upperFin"),Trace(FVector(1100,-1905,21000),FVector(0,0,21000)));
            Hulls.Add(MakeShared<FJsonValueObject>(Hull));
        }
    Report->SetArrayField(TEXT("settledRifts"),Hulls);
    Report->SetNumberField(TEXT("time"), World->GetTimeSeconds());
    if (World->GetNetMode()==NM_DedicatedServer)
        if (const auto* Settings=UFGGameUserSettings::GetFGGameUserSettings())
            Report->SetBoolField(TEXT("serverAutoPause"),Settings->GetBoolOptionValue(TEXT("FG.DSAutoPause")));
    Report->SetArrayField(TEXT("placementChecks"),PlacementChecks);
    if (const auto* Mode=World->GetAuthGameMode<AFGGameMode>())
        Report->SetStringField(TEXT("startTag"),Mode->GetStartingPointTagName().ToString());
    TArray<TSharedPtr<FJsonValue>> StartTags;
    for (TActorIterator<APlayerStart> It(World);It;++It)
        StartTags.Add(MakeShared<FJsonValueString>(It->PlayerStartTag.ToString()));
    Report->SetArrayField(TEXT("playerStartTags"),StartTags);
    bool DeferExit = false;
    if (FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostMenuFixture")))
    {
        auto* Controller=Cast<AFGPlayerController>(World->GetFirstPlayerController());
        auto* Remote=Controller?Controller->GetRemoteCallObjectOfClass<UOutpostSettingsRemoteCall>():nullptr;
        Report->SetBoolField(TEXT("settingsRemoteAvailable"),Remote!=nullptr);
        if (Remote && !MenuFixtureStarted) {Remote->ClientOpenSettings();MenuFixtureStarted=true;DeferExit=true;}
        else if (MenuFixtureStarted && !MenuScreenshotRequested)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("FactoryOutpost/settings.png"),true,false);
            MenuScreenshotRequested=true; DeferExit=true;
        }
        TArray<UUserWidget*> Menus;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this,Menus,UOutpostSettingsWidget::StaticClass(),false);
        Report->SetNumberField(TEXT("settingsWidgetCount"),Menus.Num());
        if (!Menus.IsEmpty())
        {
            Report->SetBoolField(TEXT("settingsWidgetInViewport"),Menus[0]->IsInViewport());
            Report->SetStringField(TEXT("settingsWidgetSize"),Menus[0]->GetCachedGeometry().GetLocalSize().ToString());
        }
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostHubFixture"))) DeferExit |= CaptureHubFixture(Report);
    if (!SettingsFixtureAttempted && FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostSettingsFixture")))
    {
        SettingsFixtureAttempted = true;
        const auto Settings = OutpostCheckWorldSettings(World);
        Report->SetObjectField(TEXT("settingsFixture"), Settings);
        UE_LOG(LogFactoryOutpost, Display, TEXT("World settings fixture passed=%d"), Settings->GetBoolField(TEXT("passed")));
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostCarrierFixture")))
    {
        auto* Controller = World->GetFirstPlayerController();
        if (!VisualStarted && Controller && CampaignTerrain)
            for (TActorIterator<AOutpostCampaignFoundation> It(World); It; ++It)
            {
                const FVector Site=It->DeckFrame->GetComponentLocation();
                const FVector Eye=Site+FVector(6500.,6000.,4000.);
                if (auto* Camera=World->SpawnActor<ACameraActor>(Eye,(Site-Eye).Rotation()))
                {
                    Controller->SetViewTarget(Camera);
                    VisualStarted=DeferExit=true;
                }
                break;
            }
        if (!VisualStarted && Controller)
            for (TActorIterator<AFGBuildableTradingPost> It(World); It; ++It)
                if (const auto* Carrier = It->FindComponentByClass<UOutpostCarrierComponent>())
                {
                    const FVector Site = Carrier->GetDeckFrame().GetLocation();
                    const FVector Eye = Site + FVector(6500.,6000.,4000.);
                    Controller->ConsoleCommand(TEXT("foliage.CullAll 1"),false);
                    auto* Camera = World->SpawnActor<ACameraActor>(Eye, (Site+FVector(1000.,0.,300.)-Eye).Rotation());
                    if (Camera) Controller->SetViewTarget(Camera);
                    VisualStarted = Camera != nullptr;
                    DeferExit = true;
                    break;
                }
        if (VisualStarted && !ScreenshotRequested && !DeferExit)
        {
            ScreenshotRequested = true;
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("FactoryOutpost/carrier.png"), false, false);
            DeferExit = true;
        }
        if (auto* State = AOutpostWorldState::Get(this))
        {
            Report->SetNumberField(TEXT("siteCount"), State->GetSites().Num());
            Report->SetNumberField(TEXT("nativeCommitSerial"), double(State->GetCommitSerial()));
            Report->SetNumberField(TEXT("registeredProfiles"), State->GetRegisteredProfiles().Num());
        }
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostVisualFixture")))
    {
        auto* Controller = World->GetFirstPlayerController();
        APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
        if (!VisualStarted && Pawn)
        {
            VisualStarted = true;
            FVector Site = Pawn->GetActorLocation() + FVector(0.f, 15000.f, 0.f);
            FHitResult Ground;
            if (World->LineTraceSingleByChannel(Ground, Site + FVector(0,0,50000.),
                Site - FVector(0,0,50000.), ECC_Visibility))
                Site.Z = Ground.ImpactPoint.Z + 190.;
            auto* Display = World->SpawnActor<AOutpostDisplay>();
            VisualReady = Display && Display->InitializeDisplay(FTransform(Site), 8);
            if (VisualReady)
            {
                const FVector Eye = Site + FVector(35000.f, 30000.f, 24000.f);
                auto* Camera = World->SpawnActor<ACameraActor>(Eye, (Site + FVector(0.f, 0.f, 8000.f) - Eye).Rotation());
                if (Camera) Controller->SetViewTarget(Camera);
            }
            UE_LOG(LogFactoryOutpost, Display, TEXT("Migrated visual fixture ready=%d"), VisualReady);
            DeferExit = true;
        }
        else if (VisualStarted && !ScreenshotRequested && VisualReady)
        {
            ScreenshotRequested = true;
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("FactoryOutpost/visual.png"), false, false);
            DeferExit = true;
        }
        else if (FScreenshotRequest::IsScreenshotRequested()) DeferExit = true;
        Report->SetBoolField(TEXT("migratedVisualReady"), VisualReady);
    }
    if (!PaymentFixtureAttempted && FixtureAttempted &&
        FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostPaymentFixture")))
    {
        PaymentFixtureAttempted = true;
        auto Payment = MakeShared<FJsonObject>();
        auto* Controller = World->GetFirstPlayerController();
        auto* Player = Controller ? Cast<AFGCharacterPlayer>(Controller->GetPawn()) : nullptr;
        auto* Phases = AFGGamePhaseManager::Get(World);
        UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : ProbeInventory.Get();
        AFGBuildableSpaceElevator* Elevator = nullptr;
        for (TActorIterator<AFGBuildableSpaceElevator> It(World); It; ++It) { Elevator = *It; break; }
        bool Passed = false;
        if (Inventory && Phases && Elevator)
        {
            TArray<FRemainingPhaseCost> Before, After;
            Phases->GetRemainingPhaseCosts(Before);
            if (!Before.IsEmpty() && Before[0].RemainingCost > 1)
            {
                const auto Item = Before[0].ItemClass;
                const int32 Amount = FMath::Min(20, Before[0].RemainingCost - 1);
                const int32 InventoryBefore = Inventory->GetNumItems(Item);
                const int32 Added = Inventory->AddStack(FInventoryStack(Amount, Item), true);
                const int32 Slot = Inventory->FindFirstIndexWithItemType(Item);
                if (Added == Amount && Slot >= 0) Elevator->PayOffFromInventory(Inventory, Slot);
                Phases->GetRemainingPhaseCosts(After);
                const auto* Remaining = After.FindByPredicate([&](const FRemainingPhaseCost& Row) { return Row.ItemClass == Item; });
                Passed = Remaining && Remaining->RemainingCost == Before[0].RemainingCost - Amount
                    && Inventory->GetNumItems(Item) == InventoryBefore && !Elevator->IsReadyToUpgrade();
                Payment->SetNumberField(TEXT("offered"), Amount);
                Payment->SetNumberField(TEXT("inventoryBefore"), InventoryBefore);
                Payment->SetNumberField(TEXT("inventoryAfter"), Inventory->GetNumItems(Item));
                Payment->SetNumberField(TEXT("remainingBefore"), Before[0].RemainingCost);
                Payment->SetNumberField(TEXT("remainingAfter"), Remaining ? Remaining->RemainingCost : -1);
            }
        }
        Payment->SetBoolField(TEXT("passed"), Passed);
        if (Elevator)
        {
            TInlineComponentArray<UFGFactoryConnectionComponent*> Ports;
            Elevator->GetComponents(Ports);
            UFGFactoryConnectionComponent::SortComponentList(Ports);
            TArray<FTransform> Original;
            for (const auto* Port : Ports) Original.Add(Port->GetComponentTransform());
            const auto Anchors = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
            TArray<FString> Errors;
            const FTransform InputFrame(FRotator(0.f, 90.f, 0.f), Elevator->GetActorLocation());
            bool Moved = UOutpostInputLibrary::MoveInputs(Elevator, Anchors, InputFrame, Errors);
            for (const auto& Error : Errors) UE_LOG(LogFactoryOutpost, Warning, TEXT("Input move: %s"), *Error);
            if (Moved)
                for (int32 I = 0; I < Ports.Num(); ++I)
                {
                    UE_LOG(LogFactoryOutpost, Display, TEXT("Input %s actual=%s native=%s expected=%s"),
                        *Ports[I]->GetName(), *Ports[I]->GetComponentLocation().ToString(),
                        *Ports[I]->K2_GetComponentLocation().ToString(),
                        *UOutpostLayoutLibrary::ToWorld(Anchors[I], InputFrame).GetLocation().ToString());
                    Moved &= Ports[I]->GetComponentLocation().Equals(
                        UOutpostLayoutLibrary::ToWorld(Anchors[I], InputFrame).GetLocation(), .1);
                }
            for (int32 I = 0; I < Ports.Num(); ++I) Ports[I]->SetWorldTransform(Original[I]);
            if (Moved && FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostBeltFixture")))
            {
                TArray<FRemainingPhaseCost> Due;
                Phases->GetRemainingPhaseCosts(Due);
                if (Due.Num() == 1 && Due[0].RemainingCost >= 6 && Due[0].RemainingCost % 6 == 0)
                {
                    UOutpostInputLibrary::MoveInputs(Elevator, Anchors, InputFrame, Errors);
                    BeltsStarted = BuildNativeBeltFeeds(World, Elevator, Ports, Due[0].ItemClass.Get(),
                        Due[0].RemainingCost / 6, BeltSources);
                    BeltItem = Due[0].ItemClass.Get();
                    BeltsStartedAt = World->GetTimeSeconds();
                    Report->SetBoolField(TEXT("nativeBeltSetupPassed"), BeltsStarted);
                    DeferExit = BeltsStarted;
                }
            }
            Report->SetBoolField(TEXT("nativeInputMovePassed"), Moved);
            UE_LOG(LogFactoryOutpost, Display, TEXT("Six native input move passed=%d"), Moved);
        }
        Report->SetObjectField(TEXT("nativePartialPaymentTest"), Payment);
        UE_LOG(LogFactoryOutpost, Display, TEXT("Native partial payment passed=%d"), Passed);
        for (TActorIterator<AFGBuildableTradingPost> It(World); It; ++It)
        {
            auto* Profile = NewObject<UOutpostProfile>();
            FOutpostFeatureRule Rule;
            Rule.Feature = EOutpostFeature::CraftBench;
            Rule.Override = EOutpostOverride::Disabled;
            Profile->Features.Add(Rule);
            TArray<FString> Errors;
            bool Toggled = UOutpostFacilityLibrary::ApplyFacilityOverrides(*It, Profile, Errors)
                && It->mWorkBench && It->mWorkBench->IsHidden();
            Profile->Features.Reset();
            Toggled &= UOutpostFacilityLibrary::ApplyFacilityOverrides(*It, Profile, Errors)
                && It->mWorkBench && !It->mWorkBench->IsHidden();
            Report->SetBoolField(TEXT("nativeBenchTogglePassed"), Toggled);
            UE_LOG(LogFactoryOutpost, Display, TEXT("Native bench off/inherit passed=%d"), Toggled);
            break;
        }
    }
    if (BeltsStarted)
    {
        int32 RemainingInSources = 0;
        bool SourcesValid = BeltSources.Num() == 6;
        for (const auto& Source : BeltSources)
        {
            auto* Storage = Cast<AFGBuildableStorage>(Source.Get());
            SourcesValid &= Storage && Storage->GetStorageInventory();
            if (Storage && Storage->GetStorageInventory())
                RemainingInSources += Storage->GetStorageInventory()->GetNumItems(BeltItem.Get());
        }
        auto* Phases = AFGGamePhaseManager::Get(World);
        TArray<FRemainingPhaseCost> Due;
        if (Phases) Phases->GetRemainingPhaseCosts(Due);
        int32 RemainingBill = 0;
        for (const auto& Row : Due) RemainingBill += Row.RemainingCost;
        const bool Passed = BeltFlowComplete || (SourcesValid && RemainingInSources == 0 && RemainingBill == 0);
        BeltFlowComplete |= Passed;
        const bool Pending = !Passed && World->GetTimeSeconds() - BeltsStartedAt < 150.;
        Report->SetBoolField(TEXT("nativeBeltFlowPassed"), Passed);
        Report->SetBoolField(TEXT("nativeBeltFlowPending"), Pending);
        Report->SetNumberField(TEXT("sourceItems"), RemainingInSources);
        UE_LOG(LogFactoryOutpost, Display, TEXT("Six belt flow passed=%d pending=%d sourceItems=%d billRemaining=%d"),
            Passed, Pending, RemainingInSources, RemainingBill);
        DeferExit |= Pending;
        if (Passed && Phases && FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostSendFixture")))
        {
            const bool Sequence=FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostCampaignFixture"));
            AFGBuildableSpaceElevator* SendingElevator=nullptr;
            for (TActorIterator<AFGBuildableSpaceElevator> It(World); It; ++It)
            {
                if (!SendFixtureRequested)
                {
                    if (!It->IsReadyToUpgrade() || !Phases->GetTargetGamePhase()) break;
                    auto* Controller = World->GetFirstPlayerController();
                    if (!Controller)
                    {
                        Report->SetBoolField(TEXT("nativeSendRequiresPlayerInvocation"),true);
                        break; // Native SetSpaceElevatorState requires a real initiating player.
                    }
                    SendTarget = GetPathNameSafe(Phases->GetTargetGamePhase());
                    SendStartedAt = World->GetTimeSeconds();
                    SendFixtureRequested = true;
                    UE_LOG(LogFactoryOutpost, Display, TEXT("Native send requested target=%s"), *SendTarget);
                }
                SendingElevator=*It;
                CaptureNativeSendUI(SendingElevator,Report);
                break;
            }
            // CaptureCampaign can pay the next bill and replace SendTarget.
            // Attribute this observation to the request that was in flight.
            const FString ObservedTarget=SendTarget;
            if (SendFixtureRequested && Phases->GetCurrentGamePhase() &&
                GetPathNameSafe(Phases->GetCurrentGamePhase())==ObservedTarget)
                ConfirmedSendTarget=ObservedTarget;
            const bool Sent=SendFixtureRequested && !ObservedTarget.IsEmpty() && ConfirmedSendTarget==ObservedTarget;
            if (Sequence && SendFixtureRequested && IsValid(SendingElevator))
                DeferExit |= CaptureCampaign(SendingElevator,Report);
            const bool AwaitingSend = SendFixtureRequested &&
                !Phases->GetGameIsCompleted() && World->GetTimeSeconds() - SendStartedAt < 180. &&
                (ConfirmedSendTarget!=SendTarget || World->GetTimeSeconds() - SendStartedAt < 15.);
            Report->SetBoolField(TEXT("nativeSendPassed"), Sent);
            Report->SetBoolField(TEXT("nativeSendPending"), AwaitingSend);
            Report->SetStringField(TEXT("nativeSendTarget"), ObservedTarget);
            Report->SetStringField(TEXT("nativeSendConfirmed"), ConfirmedSendTarget);
            if (SendTarget!=ObservedTarget) Report->SetStringField(TEXT("nativeSendNextTarget"),SendTarget);
            UE_LOG(LogFactoryOutpost, Display, TEXT("Native send passed=%d pending=%d"), Sent, AwaitingSend);
            DeferExit |= AwaitingSend;
        }
    }
    TArray<TSharedPtr<FJsonValue>> Buildings;
    if (FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostSaveFixture")))
    {
        if (!SaveFixtureRequested)
        {
            SaveFixtureRequested = true;
            SaveRequestedAt = World->GetTimeSeconds();
            auto* State = AOutpostWorldState::Get(this);
            auto* Session = UFGSaveSession::Get(World);
            TArray<FString> Errors;
            if (State && Session && State->ApplyBuildingProfile(TEXT("factoryoutpost.test.safe"), Errors))
            {
                auto Expected = MakeShared<FJsonObject>();
                TArray<TSharedPtr<FJsonValue>> SiteIds;
                for (const auto& Site : State->GetSites()) SiteIds.Add(MakeShared<FJsonValueString>(Site.Id.ToString()));
                Expected->SetArrayField(TEXT("siteIds"), SiteIds);
                Expected->SetStringField(TEXT("buildingProfile"), State->GetBuildingSelection().ProfileId.ToString());
                FString ExpectedJson;
                FJsonSerializer::Serialize(Expected, TJsonWriterFactory<>::Create(&ExpectedJson));
                const FString ExpectedPath = FPaths::ProjectSavedDir() / TEXT("FactoryOutpost/save-expected.json");
                IFileManager::Get().MakeDirectory(*FPaths::GetPath(ExpectedPath), true);
                FFileHelper::SaveStringToFile(ExpectedJson, *ExpectedPath);
                Session->SaveGame(TEXT("FactoryOutpost_Partial"), FOnSaveGameComplete::CreateWeakLambda(this,
                    [this](bool Success, const FText& Error, void*)
                    {
                        SaveFixtureComplete = true; SaveFixturePassed = Success;
                        UE_LOG(LogFactoryOutpost, Display, TEXT("Disposable save passed=%d error=%s"), Success, *Error.ToString());
                    }), nullptr);
            }
            else
            {
                SaveFixtureComplete = true;
                for (const auto& Error : Errors) UE_LOG(LogFactoryOutpost, Warning, TEXT("Save fixture: %s"), *Error);
            }
        }
        DeferExit |= !SaveFixtureComplete && World->GetTimeSeconds() - SaveRequestedAt < 90.;
        Report->SetBoolField(TEXT("fixtureSavePassed"), SaveFixturePassed);
    }
    if (const auto* State = AOutpostWorldState::Get(this))
    {
        Report->SetStringField(TEXT("buildingProfile"), State->GetBuildingSelection().ProfileId.ToString());
        Report->SetStringField(TEXT("progressionProfile"), State->GetProgressionSelection().ProfileId.ToString());
        TArray<TSharedPtr<FJsonValue>> Ids;
        for (const auto& Site : State->GetSites()) Ids.Add(MakeShared<FJsonValueString>(Site.Id.ToString()));
        Report->SetArrayField(TEXT("siteIds"), Ids);
        TArray<TSharedPtr<FJsonValue>> Visuals;
        for (const auto& Site:State->GetSites())
        {
            auto Row=MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("site"),Site.Id.ToString());
            Row->SetNumberField(TEXT("from"),Site.Visual.FromStage);
            Row->SetNumberField(TEXT("to"),Site.Visual.ToStage);
            Row->SetNumberField(TEXT("serial"),double(Site.Visual.Serial));
            Row->SetNumberField(TEXT("started"),Site.Visual.StartServerSeconds);
            Row->SetNumberField(TEXT("savedElapsed"),Site.Visual.SavedElapsed);
            Visuals.Add(MakeShared<FJsonValueObject>(Row));
        }
        Report->SetArrayField(TEXT("visualStates"),Visuals);
    }
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        auto* Hub = Cast<AFGBuildableTradingPost>(*It);
        auto* Elevator = Cast<AFGBuildableSpaceElevator>(*It);
        if (!Hub && !Elevator) continue;
        auto Building = MakeShared<FJsonObject>();
        Building->SetStringField(TEXT("actor"), It->GetPathName());
        Building->SetStringField(TEXT("class"), It->GetClass()->GetPathName());
        Building->SetStringField(TEXT("location"), It->GetActorLocation().ToString());
        Building->SetBoolField(TEXT("authority"), It->HasAuthority());
        if (Elevator)
        {
            Building->SetNumberField(TEXT("deliveryState"),int32(Elevator->GetSpaceElevatorState()));
            Building->SetNumberField(TEXT("upgradeTimer"),Elevator->GetSpaceElevatorUpgradeTimer());
        }
        if (const auto* Carrier = It->FindComponentByClass<UOutpostCarrierComponent>())
        {
            Building->SetBoolField(TEXT("outpostModelReady"), Carrier->IsModelReady());
            Building->SetNumberField(TEXT("outpostPhysicalParts"), Carrier->GetPhysicalPartCount());
            if (Hub)
            {
                FHitResult Well;
                const FVector Centre=Carrier->GetDeckFrame().GetLocation();
                const bool Floor=World->LineTraceSingleByChannel(Well,Centre+FVector(0,0,100.),Centre-FVector(0,0,400.),ECC_Visibility)
                    && Well.GetActor()==Hub;
                Building->SetBoolField(TEXT("centralFloorCollision"),Floor);
                if (Floor) Building->SetNumberField(TEXT("centralFloorHeight"),Well.ImpactPoint.Z-Centre.Z);
                int32 DeckHits = 0;
                for (const auto& Pad : UOutpostLayoutLibrary::GetWorkshopAnchors())
                {
                    const FVector Point = UOutpostLayoutLibrary::ToWorld(Pad, Carrier->GetDeckFrame()).GetLocation();
                    FHitResult Hit;
                    if (World->LineTraceSingleByChannel(Hit, Point+FVector(0,0,80.), Point-FVector(0,0,80.), ECC_Visibility)
                        && Hit.GetActor() == Hub) ++DeckHits;
                }
                Building->SetNumberField(TEXT("workshopDeckCollisionHits"), DeckHits);
            }
        }
        TArray<UMeshComponent*> Meshes;
        It->GetComponents(Meshes);
        TArray<TSharedPtr<FJsonValue>> Geometry;
        for (const auto* Mesh : Meshes)
        {
            auto Entry = MakeShared<FJsonObject>();
            Entry->SetStringField(TEXT("name"), Mesh->GetName());
            Entry->SetStringField(TEXT("type"), Mesh->GetClass()->GetPathName());
            Entry->SetStringField(TEXT("localTransform"), Mesh->GetRelativeTransform().ToString());
            Entry->SetBoolField(TEXT("visible"), Mesh->IsVisible());
            if (const auto* Static = Cast<UStaticMeshComponent>(Mesh))
                Entry->SetStringField(TEXT("asset"), GetPathNameSafe(Static->GetStaticMesh()));
            if (const auto* Skeletal = Cast<USkeletalMeshComponent>(Mesh))
            {
                Entry->SetStringField(TEXT("asset"), GetPathNameSafe(Skeletal->GetSkinnedAsset()));
                TArray<TSharedPtr<FJsonValue>> Bones;
                for (int32 I = 0; I < Skeletal->GetNumBones(); ++I)
                {
                    auto Bone = MakeShared<FJsonObject>();
                    const FName BoneName = Skeletal->GetBoneName(I);
                    Bone->SetStringField(TEXT("name"), BoneName.ToString());
                    Bone->SetStringField(TEXT("parent"), Skeletal->GetParentBone(BoneName).ToString());
                    Bone->SetStringField(TEXT("localLocation"),
                        It->GetActorTransform().InverseTransformPosition(Skeletal->GetBoneLocation(BoneName)).ToString());
                    Bones.Add(MakeShared<FJsonValueObject>(Bone));
                }
                Entry->SetArrayField(TEXT("bones"), Bones);
            }
            Geometry.Add(MakeShared<FJsonValueObject>(Entry));
        }
        Building->SetArrayField(TEXT("geometry"), Geometry);
        if (Hub)
        {
            Building->SetNumberField(TEXT("level"), Hub->GetTradingPostLevel());
            Building->SetStringField(TEXT("terminal"), GetPathNameSafe(Hub->mHubTerminal));
            Building->SetBoolField(TEXT("terminalParentMatches"),
                Hub->mHubTerminal && Hub->mHubTerminal->GetTradingPost() == Hub);
            Building->SetStringField(TEXT("workbench"), GetPathNameSafe(Hub->mWorkBench));
            Building->SetStringField(TEXT("storage"), GetPathNameSafe(Hub->mStorage));
            Building->SetStringField(TEXT("locker"), GetPathNameSafe(Hub->mLocker));
            Building->SetStringField(TEXT("toilet"), GetPathNameSafe(Hub->mPioneerPotty));
            Building->SetNumberField(TEXT("generators"), Hub->mGenerators.Num());
            TArray<TSharedPtr<FJsonValue>> Services;
            const auto AddService = [&](const TCHAR* Kind, AActor* Child)
            {
                if (!Child) return;
                FVector Origin, Extent;
                Child->GetActorBounds(false, Origin, Extent, true);
                auto Service = MakeShared<FJsonObject>();
                Service->SetStringField(TEXT("kind"), Kind);
                Service->SetStringField(TEXT("class"), Child->GetClass()->GetPathName());
                Service->SetStringField(TEXT("localLocation"),
                    Hub->GetActorTransform().InverseTransformPosition(Child->GetActorLocation()).ToString());
                Service->SetStringField(TEXT("boundsOrigin"), Origin.ToString());
                Service->SetStringField(TEXT("boundsExtent"), Extent.ToString());
                Service->SetBoolField(TEXT("hidden"), Child->IsHidden());
                Services.Add(MakeShared<FJsonValueObject>(Service));
            };
            AddService(TEXT("workbench"), Hub->mWorkBench);
            AddService(TEXT("storage"), Hub->mStorage);
            AddService(TEXT("locker"), Hub->mLocker);
            AddService(TEXT("toilet"), Hub->mPioneerPotty);
            AddService(TEXT("terminal"), Hub->mHubTerminal);
            AddService(TEXT("calendar"), Hub->mCalendar);
            AddService(TEXT("minigame"), Hub->mMiniGame);
            for (int32 I=0;I<Hub->mGenerators.Num();++I)
                AddService(*FString::Printf(TEXT("generator%d"),I+1),Hub->mGenerators[I]);
            Building->SetArrayField(TEXT("services"), Services);
        }
        TArray<UFGFactoryConnectionComponent*> Connections;
        It->GetComponents(Connections);
        TArray<TSharedPtr<FJsonValue>> Ports;
        for (auto* Connection : Connections)
        {
            auto Port = MakeShared<FJsonObject>();
            Port->SetStringField(TEXT("name"), Connection->GetName());
            Port->SetStringField(TEXT("localLocation"),
                It->GetActorTransform().InverseTransformPosition(Connection->GetConnectorLocation()).ToString());
            Port->SetStringField(TEXT("normal"), Connection->GetConnectorNormal().ToString());
            Port->SetNumberField(TEXT("direction"), int32(Connection->GetDirection()));
            Port->SetBoolField(TEXT("connected"), Connection->IsConnected());
            Port->SetBoolField(TEXT("registered"), Connection->IsRegistered());
            Port->SetBoolField(TEXT("hasInventory"), Connection->GetInventory() != nullptr);
            Ports.Add(MakeShared<FJsonValueObject>(Port));
        }
        Building->SetArrayField(TEXT("ports"), Ports);
        Buildings.Add(MakeShared<FJsonValueObject>(Building));
    }
    Report->SetArrayField(TEXT("buildings"), Buildings);
    TArray<TSharedPtr<FJsonValue>> RecipeInfo;
    auto* RecipeManager=AFGRecipeManager::Get(World);
    for (const TCHAR* Path:{TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_TradingPost.Recipe_TradingPost_C"),
        TEXT("/Game/FactoryGame/Recipes/Buildings/TowTruck/Recipe_SpaceElevator.Recipe_SpaceElevator_C")})
        if (auto* Recipe=LoadClass<UFGRecipe>(nullptr,Path))
        {
            auto Entry=MakeShared<FJsonObject>();
            Entry->SetStringField(TEXT("recipe"),Path);
            const auto Products=UFGRecipe::GetProducts(Recipe);
            if (!Products.IsEmpty() && Products[0].ItemClass)
            {
                UClass* BuildClass=UFGBuildDescriptor::GetBuildClass(Products[0].ItemClass.Get());
                Entry->SetStringField(TEXT("buildClass"),GetPathNameSafe(BuildClass));
                Entry->SetBoolField(TEXT("buildingAvailable"),RecipeManager&&RecipeManager->IsBuildingAvailable(BuildClass));
            }
            Entry->SetBoolField(TEXT("recipeAvailable"),RecipeManager&&RecipeManager->IsRecipeAvailable(Recipe));
            RecipeInfo.Add(MakeShared<FJsonValueObject>(Entry));
        }
    Report->SetArrayField(TEXT("nativeRecipes"),RecipeInfo);
    TArray<TSharedPtr<FJsonValue>> Definitions;
    for (const TCHAR* NativeClass : {
        TEXT("/Game/FactoryGame/Buildable/Factory/TradingPost/Build_TradingPost.Build_TradingPost_C"),
        TEXT("/Game/FactoryGame/Buildable/Factory/SpaceElevator/Build_SpaceElevator.Build_SpaceElevator_C") })
    {
        auto Definition = MakeShared<FJsonObject>();
        UClass* Class = LoadClass<AActor>(nullptr, NativeClass);
        Definition->SetStringField(TEXT("class"), NativeClass);
        Definition->SetBoolField(TEXT("loaded"), Class != nullptr);
        if (Class)
        {
            UObject* Defaults = Class->GetDefaultObject();
            // Serialize native defaults for child recipes, service locations and upgrade gates.
            for (TFieldIterator<FProperty> Field(Class); Field; ++Field)
            {
                const FString Name = Field->GetName();
                if (!(Name.Contains(TEXT("Location")) || Name.Contains(TEXT("Recipe"))
                    || Name.Contains(TEXT("Visibility")) || Name.Contains(TEXT("InventorySize"))
                    || Name.Contains(TEXT("ProjectAssembly")) || Name.Contains(TEXT("DefaultResources"))
                    || Name == TEXT("mStages") || Name == TEXT("mMeshes") || Name == TEXT("mSkeletalMeshSoftPtr")))
                    continue;
                FString Value;
                Field->ExportText_InContainer(0, Value, Defaults, Defaults, Defaults, PPF_None);
                Definition->SetStringField(Name, Value);
                if (const auto* ObjectField = CastField<FObjectPropertyBase>(*Field))
                    if (auto* Component = Cast<USceneComponent>(ObjectField->GetObjectPropertyValue_InContainer(Defaults)))
                        Definition->SetStringField(Name + TEXT("Transform"), Component->GetRelativeTransform().ToString());
            }
        }
        Definitions.Add(MakeShared<FJsonValueObject>(Definition));
    }
    Report->SetArrayField(TEXT("nativeDefaults"), Definitions);
    if (FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostValidate")))
    {
        auto* Profile = NewObject<UOutpostProfile>();
        TArray<FString> Errors;
        bool Passed = Profile->Validate(Errors);
        Passed &= Profile->IsFeatureEnabled(EOutpostFeature::ConveyorInputs);
        Passed &= !Profile->IsFeatureEnabled(EOutpostFeature::LinkedStorage);
        FOutpostFeatureRule Rule;
        Rule.Feature = EOutpostFeature::ConveyorInputs;
        Rule.Override = EOutpostOverride::Disabled;
        Profile->Features.Add(Rule);
        Passed &= !Profile->IsFeatureEnabled(Rule.Feature);
        Profile->Features.Add(Rule);
        Passed &= !Profile->Validate(Errors);
        Profile->Features.Reset();
        FOutpostOrder A; A.Id = TEXT("sample.a"); A.Prerequisites.Add(TEXT("sample.b"));
        FOutpostOrder B; B.Id = TEXT("sample.b"); B.Prerequisites.Add(TEXT("sample.a"));
        Profile->Orders = {A, B};
        Passed &= !Profile->Validate(Errors);
        Profile->Orders[1].Prerequisites.Reset();
        Passed &= Profile->Validate(Errors);
        Profile->Orders[1].Movements.Add(9);
        Passed &= !Profile->Validate(Errors);
        const auto Ports = UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
        const auto Pads = UOutpostLayoutLibrary::GetWorkshopAnchors();
        Passed &= Ports.Num() == 6 && Pads.Num() == 12;
        const FTransform Rotation(FRotator(0.f, 90.f, 0.f), FVector(100.f, 200.f, 50.f));
        Passed &= Ports.IsValidIndex(0) && UOutpostLayoutLibrary::ToWorld(Ports[0], Rotation).GetLocation().Equals(
            Rotation.TransformPosition(Ports[0].LocalTransform.GetLocation()), .01);
        Report->SetBoolField(TEXT("profileRuleChecksPassed"),Passed);
        const auto* Registry=World->GetSubsystem<UOutpostProviderRegistry>();
        const auto* BoundState=AOutpostWorldState::Get(this);
        const auto Identity=Registry?Registry->GetEffectiveProfile():FOutpostProfileState{};
        const auto Diagnostics=Registry?Registry->GetDiagnostics():TArray<FString>{};
        FString Expected,ExpectedExtension;
        FParse::Value(FCommandLine::Get(),TEXT("FactoryOutpostExpectedProfile="),Expected);
        FParse::Value(FCommandLine::Get(),TEXT("FactoryOutpostExpectedExtension="),ExpectedExtension);
        TArray<TSharedPtr<FJsonValue>> Extensions;
        for (const auto& Id:Identity.Extensions) Extensions.Add(MakeShared<FJsonValueString>(Id.ToString()));
        Report->SetArrayField(TEXT("effectiveExtensions"),Extensions);
        Report->SetNumberField(TEXT("effectiveRevision"),Identity.Revision);
        const bool ExtensionMatched=ExpectedExtension.IsEmpty() ||
            (ExpectedExtension.Equals(TEXT("None"),ESearchCase::IgnoreCase)?Identity.Extensions.IsEmpty():
             Identity.Extensions.ContainsByPredicate([&](FName Id)
                { return Id.ToString().Equals(ExpectedExtension,ESearchCase::IgnoreCase); }));
        const bool Bound=Registry && Registry->IsProfileReady() && Diagnostics.IsEmpty() &&
            BoundState && BoundState->SupportsWorldPlan() && !Identity.Id.IsNone() &&
            !Identity.ProviderId.IsNone() && !Identity.Fingerprint.IsEmpty() && ExtensionMatched &&
            Identity.Fingerprint==UOutpostProviderLibrary::ActiveFingerprint(this) &&
            (Expected.IsEmpty() || Identity.Id.ToString().Equals(Expected,ESearchCase::IgnoreCase));
        Report->SetStringField(TEXT("effectiveProfile"),Identity.Id.ToString());
        Report->SetStringField(TEXT("effectiveProvider"),Identity.ProviderId.ToString());
        Report->SetStringField(TEXT("profileDiagnostics"),FString::Join(Diagnostics,TEXT(" | ")));
        Report->SetBoolField(TEXT("profileBindingPassed"),Bound);
        Passed &= Bound;
        Report->SetBoolField(TEXT("profileChecksPassed"), Passed);
        UE_LOG(LogFactoryOutpost, Display, TEXT("Profile checks passed=%d"), Passed);
    }
    if (auto* Phases = AFGGamePhaseManager::Get(World))
    {
        Report->SetStringField(TEXT("phase"), GetPathNameSafe(Phases->GetCurrentGamePhase()));
        Report->SetStringField(TEXT("target"), GetPathNameSafe(Phases->GetTargetGamePhase()));
        Report->SetBoolField(TEXT("completed"), Phases->GetGameIsCompleted());
        TArray<FRemainingPhaseCost> Remaining;
        Phases->GetRemainingPhaseCosts(Remaining);
        TArray<TSharedPtr<FJsonValue>> Bill;
        for (const auto& Cost : Remaining)
        {
            auto Row = MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("item"), GetPathNameSafe(Cost.ItemClass.Get()));
            Row->SetNumberField(TEXT("total"), Cost.TotalCost);
            Row->SetNumberField(TEXT("remaining"), Cost.RemainingCost);
            Bill.Add(MakeShared<FJsonValueObject>(Row));
        }
        Report->SetArrayField(TEXT("bill"), Bill);
    }
    if (auto* Schematics = AFGSchematicManager::Get(World))
    {
        Report->SetBoolField(TEXT("shipAtHub"), Schematics->IsShipAtTradingPost());
        Report->SetNumberField(TEXT("shipReturnSeconds"), Schematics->GetTimeUntilShipReturn());
    }
    if (auto* State = World->GetGameState<AFGGameState>())
    {
        Report->SetBoolField(TEXT("hubBuilt"), State->IsTradingPostBuilt());
        Report->SetBoolField(TEXT("elevatorBuilt"), State->IsSpaceElevatorBuilt());
        Report->SetStringField(TEXT("assembly"), GetPathNameSafe(State->GetProjectAssembly()));
    }
    FString Json;
    FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
    const FString Path = FPaths::ProjectSavedDir() / TEXT("FactoryOutpost")
        / FString::Printf(TEXT("native-%s-%d-%d.json"), *World->GetName(), int32(World->GetNetMode()), CaptureIndex++);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    const bool Saved = FFileHelper::SaveStringToFile(Json, *Path);
    UE_LOG(LogFactoryOutpost, Display, TEXT("Native capture buildings=%d saved=%d path=%s"), Buildings.Num(), Saved, *Path);
    if (!DeferExit && FParse::Param(FCommandLine::Get(), TEXT("FactoryOutpostExitAfterProbe")))
        FPlatformMisc::RequestExit(false);
    return Saved ? Path : FString();
}
