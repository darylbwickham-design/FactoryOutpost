#include "OutpostWorldState.h"
#include "OutpostDelivery.h"
#include "OutpostCampaignSite.h"
#include "OutpostProfileLibrary.h"
#include "OutpostProvider.h"
#include "OutpostWorldSubsystem.h"
#include "OutpostCarrierComponent.h"
#include "OutpostCampaignFoundation.h"
#include "OutpostDisplay.h"
#include "OutpostShell.h"
#include "Subsystem/SubsystemActorManager.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Buildables/FGBuildableStorage.h"
#include "FGInventoryComponent.h"
#include "FGGamePhaseManager.h"
#include "FGGamePhase.h"
#include "EngineUtils.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "FGGameMode.h"
#include "FGSaveSession.h"
#include "Misc/PackageName.h"

static float OutpostServerSeconds(UWorld* World)
{
    const auto* State=World->GetGameState();
    return State?State->GetServerWorldTimeSeconds():World->GetTimeSeconds();
}
static int32 OutpostNativeVisualStage(UFGGamePhase* Phase)
{
    static const int32 Stages[]={1,3,5,6,7,8,8,8};
    for (int32 I=0;I<UE_ARRAY_COUNT(Stages);++I)
        if (GetPathNameSafe(Phase)==FString::Printf(TEXT("/Game/FactoryGame/GamePhases/GP_Project_Assembly_Phase_%d.GP_Project_Assembly_Phase_%d"),I,I)) return Stages[I];
    return INDEX_NONE;
}

void FOutpostProfileSelection::Capture(FName Provider, const UOutpostProfile& Profile)
{
    ProfileId = Profile.Id; ProviderId = Provider; ApiVersion = Profile.ApiVersion;
    DefinitionVersion = Profile.DefinitionVersion; RequiredProviders = Profile.RequiredProviders;
    Features = Profile.Features; Inputs = Profile.Inputs; Pads=Profile.Pads; ConstructionBills=Profile.ConstructionBills; LinkedStorageRange = Profile.LinkedStorageRange;
    Tiers = Profile.Tiers; Orders = Profile.Orders; NativeBills = Profile.NativeBills;
}

UOutpostProfile* FOutpostProfileSelection::Materialize(UObject* Outer) const
{
    auto* Profile = NewObject<UOutpostProfile>(Outer);
    Profile->Id = ProfileId; Profile->ApiVersion = ApiVersion; Profile->DefinitionVersion = DefinitionVersion;
    Profile->RequiredProviders = RequiredProviders; Profile->Features = Features; Profile->Inputs = Inputs; Profile->Pads=Pads; Profile->ConstructionBills=ConstructionBills;
    Profile->LinkedStorageRange = LinkedStorageRange; Profile->Tiers = Tiers; Profile->Orders = Orders; Profile->NativeBills = NativeBills;
    return Profile;
}

AOutpostWorldState::AOutpostWorldState()
{
    ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer_Replicate;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = false;
}

AOutpostWorldState* AOutpostWorldState::Get(const UObject* WorldContext)
{
    auto* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    auto* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
    return Manager ? Manager->GetSubsystemActor<AOutpostWorldState>() : nullptr;
}

void AOutpostWorldState::Init()
{
    Super::Init();
    TArray<FString> Errors;
    if (HasAuthority())
    {
        RegisterProvider(TEXT("factoryoutpost"), 1, Errors);
        RegisterProfile(TEXT("factoryoutpost"), UOutpostProfileLibrary::MakeVanillaProfile(this), Errors);
    }
    EffectiveBuildingProfile = BuildingSelection.Materialize(this);
}

bool AOutpostWorldState::ActivateProvider(FString& Error)
{
    const auto* Registry=GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
    const auto* D=Registry->Pending.Get();
    const FString Hash=Registry->State.Fingerprint;
    const auto* Plan=GetWorld()->GetSubsystem<UOutpostPlan>()->GetPlan();
    if (!Plan || (!ProfileFingerprint.IsEmpty() && ProfileFingerprint!=Hash))
    { Error=TEXT("Restore the original Outpost profile and balance revisions before loading this save."); return false; }
    if (!D) return true;
    TArray<FString> Issues;
    for (FName Provider:Plan->Providers) if (!RegisterProvider(Provider,1,Issues)) break;
    if (Issues.IsEmpty()) RegisterProvider(D->Plugin,1,Issues);
    if (Issues.IsEmpty()) for (const auto& Request:Registry->Requests)
        if (!RegisterProvider(Request->ProviderId,1,Issues)) break;
    if (Issues.IsEmpty() && D->Building) RegisterProfile(D->Plugin,D->Building,Issues);
    if (Issues.IsEmpty() && D->Progression) RegisterProfile(D->Plugin,D->Progression,Issues);
    if (Issues.IsEmpty() && D->Building)
    {
        if (!ValidateConstructionBills(*D->Building,Issues) && Issues.IsEmpty()) Issues.Add(TEXT("Invalid construction bill."));
        for (const auto& Site:Sites) for (const auto& Occupied:Site.Sockets)
            if (!D->Building->IsPadEnabled(Occupied.SocketId) ||
                (Occupied.Occupant && !D->Building->AcceptsPadOccupant(Occupied.SocketId,Occupied.Occupant)))
                Issues.Add(TEXT("Occupied pad incompatible with provider: ")+Occupied.SocketId.ToString());
    }
    if (Issues.IsEmpty() && D->Progression)
    {
        TGuardValue<bool> Pass(PreparingProvider,true);
        TGuardValue<TObjectPtr<UOutpostProfile>> View(EffectiveBuildingProfile,D->Building?D->Building:EffectiveBuildingProfile);
        if (!SetProgression(D->Plugin,*D->Progression,Issues,true,false) && Issues.IsEmpty())
            Issues.Add(TEXT("Outpost progression preflight failed."));
    }
    if (!Issues.IsEmpty()) { Error=FString::Join(Issues,TEXT(" ")); return false; }
    // Both domains have passed without grants, recipe writes or charges.
    if (D->Building) BuildingSelection.Capture(D->Plugin,*D->Building);
    if (D->Progression) ProgressionSelection.Capture(D->Plugin,*D->Progression);
    EffectiveBuildingProfile=BuildingSelection.Materialize(this);
    return true;
}

bool AOutpostWorldState::BindProvider(FString& Error)
{
    auto* Coordinator=GetWorld()->GetSubsystem<UOutpostPlan>();
    const auto* Plan=Coordinator?Coordinator->GetPlan():nullptr;
    auto* Registry=GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
    if (!Plan || !Coordinator->HasApplied() || !Registry || SaveSchema!=1 ||
        (BoundPlan.IsBound() && !BoundPlan.Matches(Plan->Stamp)))
    { Error=TEXT("Factory Outpost needs the original world plan or a fresh matching save."); return false; }
    if (HasAuthority())
    {
        if (!BoundPlan.IsBound() && !ProviderState.Id.IsNone())
        { Error=TEXT("The saved Outpost profile has lost its plan identity. Restore the original save."); return false; }
        if (!ValidateSavedSites(!BoundPlan.IsBound(),Error)) return false;
        if (Registry->bResolver && ProviderState.Id.IsNone())
        {
            const auto* Session=UFGSaveSession::Get(GetWorld());
            const auto* Mode=GetWorld()->GetAuthGameMode<AFGGameMode>();
            if (BoundPlan.IsBound() || (Mode && Mode->GetLoadData().IsValidLoad) ||
                GetWorld()->URL.HasOption(AFGGameMode::LoadGameOption) ||
                (Session && Session->GetLoadedSaveHeader().SaveDateTime.GetTicks()>0))
            { Error=TEXT("Explicit Outpost profiles require a matching world binding or a new world."); return false; }
        }
    }
    else if (!BoundPlan.IsBound() || ProviderState.Id.IsNone()) return false;

    // The world plan alone does not identify local extension/JSON contents.
    // A peer must match both identities before installing the presentation.
    if (!Registry->Bind(*this,ProviderState,Error)) return false;
    if (HasAuthority())
    {
        ProviderState=Registry->State;
        ProfileFingerprint=ProviderState.Fingerprint;
        BoundPlan=Plan->Stamp;
        ForceNetUpdate();
    }
    else if (ProfileFingerprint!=Registry->State.Fingerprint)
    { Error=TEXT("Outpost client and server profile fingerprints differ."); return false; }
    EffectiveBuildingProfile=BuildingSelection.Materialize(this);
    if (!UOutpostCampaignSite::HasRecipeProvider(this))
    {
        auto* Adapter=GetWorld()->GetSubsystem<UOutpostWorldSubsystem>();
        if ((!Adapter || !Adapter->InstallNativeBuildingReplacements()) && Registry->Pending)
        { Error=TEXT("Unable to install the selected Outpost building replacements."); return false; }
    }
    return true;
}

void AOutpostWorldState::RefuseBinding(const FString& Error)
{
    if (BindingFailed) return;
    BindingFailed=true;
    UE_LOG(LogTemp,Error,TEXT("Outpost activation stopped. %s"),*Error);
    if (auto* Registry=GetWorld()->GetSubsystem<UOutpostProviderRegistry>())
    {
        Registry->Errors.AddUnique(Error);
        Registry->Undo();
    }
    if (auto* Coordinator=GetWorld()->GetSubsystem<UOutpostPlan>(); Coordinator && Coordinator->HasApplied())
        Coordinator->RejectAppliedWorld(Error);
    if (!HasAuthority())
        if (auto* Controller=GetWorld()->GetFirstPlayerController())
            Controller->ClientReturnToMainMenuWithTextReason(FText::FromString(Error));
}

void AOutpostWorldState::BeginPlay()
{
    Super::BeginPlay();
    Started=true;
    if (!HasAuthority())
    {
        RulesReplicated();
        return;
    }
    FString Error;
    if (!BindProvider(Error)) { RefuseBinding(Error); return; }
    if (UOutpostCampaignSite::HasRecipeProvider(this))
    {
        UpdateSchematicTiers();
        RefreshCombinedSites();
        GetWorld()->GetTimerManager().SetTimer(RefreshTimer,this,&AOutpostWorldState::RefreshCombinedSites,.5f,true);
    }
    else
    {
        const float Now=OutpostServerSeconds(GetWorld());
        for (auto& Site:Sites) Site.Visual.StartServerSeconds=Now-Site.Visual.SavedElapsed;
        UpdateSchematicTiers();
        UpdateNativeBills();
        UpdateConstructionBills();
        GetWorld()->GetTimerManager().SetTimer(RefreshTimer,this,&AOutpostWorldState::Refresh,.5f,true);
    }
    GetWorld()->GetSubsystem<UOutpostProviderRegistry>()->Publish();
}

bool AOutpostWorldState::SupportsWorldPlan() const
{
    const auto* Coordinator=GetWorld()?GetWorld()->GetSubsystem<UOutpostPlan>():nullptr;
    const auto* Plan=Coordinator?Coordinator->GetPlan():nullptr;
    const auto* Registry=GetWorld()?GetWorld()->GetSubsystem<UOutpostProviderRegistry>():nullptr;
    return !BindingFailed && Registry && Registry->bBound && Plan && Coordinator->HasApplied() &&
        BoundPlan.Matches(Plan->Stamp) && ProviderState.Matches(Registry->State);
}

bool AOutpostWorldState::ValidateSavedSites(bool bAllowLegacy, FString& Error) const
{
    if (SaveSchema != 1)
    {
        Error = TEXT("Outpost site schema is unsupported. Open the save in its matching release.");
        return false;
    }
    const int32 LastMotion = UOutpostLayoutLibrary::GetMotionStageCount();
    const auto ValidMotion = [LastMotion](int32 Motion) { return Motion >= 1 && Motion <= LastMotion; };
    if (PendingRiftMovements.ContainsByPredicate([&](int32 Motion) { return !ValidMotion(Motion); }))
    {
        Error = TEXT("A saved movement refers to an unavailable Rift clip.");
        return false;
    }
    TSet<FGuid> SiteIds, OccupiedIds;
    TSet<FSoftObjectPath> OccupiedActors;
    const auto Pads = UOutpostLayoutLibrary::GetEquipmentAnchors();
    const auto ValidBinding = [&](const FOutpostActorBinding& Identity, const AActor* Actor)
    {
        if (!Identity.IsBound()) return !Actor || (bAllowLegacy && Actor->GetWorld() == GetWorld());
        return Identity.ActorPath.IsValid() && Identity.ActorClass.IsValid() &&
            (!Actor || Identity.Matches(Actor, GetWorld()));
    };
    for (const auto& Site : Sites)
    {
        if (!Site.Id.IsValid() || SiteIds.Contains(Site.Id) ||
            !ValidBinding(Site.HubIdentity, Site.Hub.Get()) || !ValidBinding(Site.RiftIdentity, Site.Rift.Get()) ||
            !ValidBinding(Site.FoundationIdentity, Site.Foundation.Get()) ||
            !ValidBinding(Site.StorageIdentity, Site.LinkedStorage.Get()))
        {
            Error = TEXT("A saved Outpost site has a missing, duplicate or mismatched building or storage identity.");
            return false;
        }
        SiteIds.Add(Site.Id);
        if (Site.Visual.Settlement.Installed<INDEX_NONE || Site.Visual.Settlement.Installed>LastMotion ||
            Site.Visual.Settlement.Pending<INDEX_NONE || Site.Visual.Settlement.Pending>LastMotion ||
            Site.Visual.FromStage < 0 || Site.Visual.ToStage < 0 ||
            Site.Visual.FromStage > LastMotion || Site.Visual.ToStage > LastMotion ||
            !FMath::IsFinite(Site.Visual.SavedElapsed) || Site.Visual.SavedElapsed < -1.f ||
            Site.Visual.RequestedMovements.ContainsByPredicate([&](int32 Motion) { return !ValidMotion(Motion); }))
        {
            Error = TEXT("A saved Outpost site has invalid pending motion.");
            return false;
        }
        TSet<FName> Seats;
        for (const auto& Socket : Site.Sockets)
        {
            const FSoftObjectPath Path = Socket.Identity.IsBound() ? Socket.Identity.ActorPath : FSoftObjectPath(Socket.Occupant.Get());
            if (Socket.ProviderId.IsNone() || Seats.Contains(Socket.SocketId) || Path.IsNull() ||
                !Pads.ContainsByPredicate([&](const auto& Pad) { return Pad.Id == Socket.SocketId; }) ||
                !ValidBinding(Socket.Identity, Socket.Occupant.Get()) || OccupiedActors.Contains(Path) ||
                (Socket.Identity.IsBound() && OccupiedIds.Contains(Socket.Identity.Id)))
            {
                Error = FString::Printf(TEXT("Saved pad %s has an invalid or repeated occupant."), *Socket.SocketId.ToString());
                return false;
            }
            Seats.Add(Socket.SocketId);
            OccupiedActors.Add(Path);
            if (Socket.Identity.IsBound()) OccupiedIds.Add(Socket.Identity.Id);
        }
    }
    return true;
}

void AOutpostWorldState::EndPlay(const EEndPlayReason::Type Reason)
{
    Started=false;
    RestoreSchematicTiers();
    RestoreNativeBills();
    RestoreConstructionBills();
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
        if (auto* Phases = AFGGamePhaseManager::Get(GetWorld()))
            Phases->mOnCurrentGamePhaseUpdated.RemoveDynamic(this, &AOutpostWorldState::NativePhaseChanged);
    }
    Super::EndPlay(Reason);
}

void AOutpostWorldState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AOutpostWorldState, SaveSchema);
    DOREPLIFETIME(AOutpostWorldState, BoundPlan);
    DOREPLIFETIME(AOutpostWorldState, ProviderState);
    DOREPLIFETIME(AOutpostWorldState, ProfileFingerprint);
    DOREPLIFETIME(AOutpostWorldState, BuildingSelection);
    DOREPLIFETIME(AOutpostWorldState, ProgressionSelection);
    DOREPLIFETIME(AOutpostWorldState, Sites);
    DOREPLIFETIME(AOutpostWorldState, AdoptedBuildings);
    DOREPLIFETIME(AOutpostWorldState, CommitSerial);
    DOREPLIFETIME(AOutpostWorldState, CompletedOrders);
    DOREPLIFETIME(AOutpostWorldState, CustomVisualStage);
}

void AOutpostWorldState::GatherDependencies_Implementation(TArray<UObject*>& Out)
{
    for (const auto& Building:AdoptedBuildings)
        if (IsValid(Building)) Out.AddUnique(Building.Get());
    for (const auto& Site : Sites)
    {
        if (Site.Hub) Out.Add(Site.Hub);
        if (Site.Rift) Out.Add(Site.Rift);
        if (Site.Foundation) Out.Add(Site.Foundation);
        if (Site.LinkedStorage) Out.Add(Site.LinkedStorage);
        for (const auto& Socket : Site.Sockets) if (Socket.Occupant) Out.Add(Socket.Occupant);
    }
}

void AOutpostWorldState::PreSaveGame_Implementation(int32 SaveVersion,int32 GameVersion)
{
    const float Now=OutpostServerSeconds(GetWorld());
    for (auto& Site:Sites)
        if (Site.bRiftLoaded) Site.Visual.SavedElapsed=FMath::Clamp(Now-Site.Visual.StartServerSeconds,-1.f,
            FMath::Max(0.f,AOutpostDisplay::StageEnd(Site.Visual.ToStage)-AOutpostDisplay::StageEnd(Site.Visual.FromStage)));
}

namespace
{
template <class T>
bool ReconcileActor(FOutpostActorBinding& Binding, TObjectPtr<T>& Reference, UWorld* World)
{
    if (!Binding.IsBound() && IsValid(Reference)) Binding.Bind(Reference.Get(), World);
    Reference = Cast<T>(Binding.Resolve(World, Reference.Get()));
    if (const auto* Buildable = Cast<AFGBuildable>(Reference.Get()); Buildable && Buildable->GetIsDismantled())
    {
        Reference = nullptr;
        Binding = {};
        return true;
    }
    return false;
}
}

void AOutpostWorldState::ReconcileSiteActors(FOutpostSiteState& Site)
{
    ReconcileActor(Site.HubIdentity, Site.Hub, GetWorld());
    ReconcileActor(Site.FoundationIdentity, Site.Foundation, GetWorld());
    ReconcileActor(Site.StorageIdentity, Site.LinkedStorage, GetWorld());
    for (int32 Index = Site.Sockets.Num() - 1; Index >= 0; --Index)
    {
        auto& Socket = Site.Sockets[Index];
        if (ReconcileActor(Socket.Identity, Socket.Occupant, GetWorld())) Site.Sockets.RemoveAt(Index);
    }
}

bool AOutpostWorldState::RegisterProvider(FName ProviderId, int32 ApiVersion, TArray<FString>& Errors)
{
    Errors.Reset();
    if (!HasAuthority()) Errors.Add(TEXT("Provider registration requires the server."));
    if (ProviderId.IsNone() || ApiVersion != 1) Errors.Add(TEXT("Provider needs a stable ID and supported API version."));
    if (const auto* Existing = ProviderVersions.Find(ProviderId))
        if (*Existing != ApiVersion) Errors.Add(TEXT("Conflicting provider version: ") + ProviderId.ToString());
    if (!Errors.IsEmpty()) return false;
    ProviderVersions.Add(ProviderId, ApiVersion);
    return true;
}

bool AOutpostWorldState::RegisterProfile(FName ProviderId, const UOutpostProfile* Profile, TArray<FString>& Errors)
{
    Errors.Reset();
    if (!HasAuthority()) Errors.Add(TEXT("Profile registration requires the server."));
    if (!ProviderVersions.Contains(ProviderId)) Errors.Add(TEXT("Register the owning provider first."));
    TArray<FString> DefinitionErrors;
    const auto* Registry=GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
    const auto* Policy=Registry?Registry->Pending.Get():nullptr;
    const bool NativeRoute=!Policy || Profile!=Policy->Building.Get() || Policy->RiftControl==EOutpostControl::Native;
    if (!Profile || !Profile->ValidatePolicy(DefinitionErrors,NativeRoute))
    {
        Errors.Append(DefinitionErrors);
        if (!Profile) Errors.Add(TEXT("Profile is missing."));
    }
    if (!Errors.IsEmpty()) return false;
    const FString Prefix = ProviderId.ToString() + TEXT(".");
    if (!Profile->Id.ToString().StartsWith(Prefix, ESearchCase::IgnoreCase))
        Errors.Add(TEXT("Profile ID must use the owning provider's namespace."));
    if (const FName* RegisteredOwner = ProfileOwners.Find(Profile->Id))
    {
        if (*RegisteredOwner != ProviderId) Errors.Add(TEXT("Profile ID is already owned by ") + RegisteredOwner->ToString());
        else
        {
            // Duplicate registration of the same definition is harmless; differing definitions conflict.
            const UOutpostProfile* Existing = Profiles.FindChecked(Profile->Id);
            FOutpostProfileSelection Previous, Incoming;
            Previous.Capture(ProviderId, *Existing);
            Incoming.Capture(ProviderId, *Profile);
            if (!FOutpostProfileSelection::StaticStruct()->CompareScriptStruct(&Previous, &Incoming, PPF_None))
                Errors.Add(TEXT("Profile ID has a different registered definition: ") + Profile->Id.ToString());
            if (Errors.IsEmpty()) return true;
        }
    }
    if (!Errors.IsEmpty()) return false;
    Profiles.Add(Profile->Id, DuplicateObject<UOutpostProfile>(Profile, this));
    ProfileOwners.Add(Profile->Id, ProviderId);
    return true;
}

TArray<FName> AOutpostWorldState::GetRegisteredProfiles() const
{
    TArray<FName> Ids;
    Profiles.GetKeys(Ids);
    Ids.Sort(FNameLexicalLess());
    return Ids;
}

const UOutpostProfile* AOutpostWorldState::FindRegisteredProfile(FName Id) const
{
    const auto* Profile = Profiles.Find(Id);
    return Profile ? Profile->Get() : nullptr;
}

const UOutpostProfile* AOutpostWorldState::GetBuildingProfile() const
{
    return SaveSchema == 1 ? EffectiveBuildingProfile.Get() : nullptr;
}

// Both placed and adopted carriers are attached to one of the two native classes.
// Include newly loaded carriers even before the next site reconciliation.
template<class Visitor>
static void VisitOutpostCarriers(UWorld* World,Visitor Visit)
{
    for (TActorIterator<AFGBuildableTradingPost> It(World); It; ++It)
        if (auto* Carrier=It->FindComponentByClass<UOutpostCarrierComponent>()) Visit(Carrier);
    for (TActorIterator<AFGBuildableSpaceElevator> It(World); It; ++It)
        if (auto* Carrier=It->FindComponentByClass<UOutpostCarrierComponent>()) Visit(Carrier);
}

bool AOutpostWorldState::ApplyBuildingProfile(FName ProfileId, TArray<FString>& Errors)
{
    const auto* Entry = Profiles.Find(ProfileId);
    if (!Entry) { Errors = {TEXT("Unknown profile: ") + ProfileId.ToString()}; return false; }
    return SetBuildingRules(Entry->Get(), ProfileOwners.FindChecked(ProfileId), Errors, false);
}

bool AOutpostWorldState::SetLinkedStorageRange(float Centimetres, TArray<FString>& Errors, bool bPreview)
{
    auto* Draft = BuildingSelection.Materialize(this);
    if (!Draft) return false;
    Draft->LinkedStorageRange = Centimetres;
    return SetBuildingRules(Draft, BuildingSelection.ProviderId, Errors, bPreview);
}

bool AOutpostWorldState::SetBuildingRules(const UOutpostProfile* Profile, FName OwningProvider,
    TArray<FString>& Errors, bool bPreview, bool bNotify)
{
    const auto* Definition=UOutpostProviderLibrary::Active(this);
    if ((Definition && Definition->Building) || UOutpostCampaignSite::HasRecipeProvider(this) || !SupportsWorldPlan())
    {
        Errors={TEXT("The active plan owns or has blocked the building rules.")};
        return false;
    }
    Errors.Reset();
    if (!HasAuthority() || SaveSchema != 1 || ApplyingRules || SubmittingOrder)
    { Errors.Add(TEXT("World settings cannot be changed in the current state.")); return false; }
    if (!Profile->Validate(Errors) || !ValidateConstructionBills(*Profile,Errors)) return false;
    if (!Profile->IsFeatureEnabled(EOutpostFeature::ManualDelivery)
        && ProgressionSelection.Orders.ContainsByPredicate([this](const FOutpostOrder& Order)
            { return !CompletedOrders.Contains(Order.Id); }))
        Errors.Add(TEXT("Manual delivery is required by unfinished custom shipments."));
    for (FName Provider : Profile->RequiredProviders)
        if (!ProviderVersions.Contains(Provider)) Errors.Add(TEXT("Missing required provider: ") + Provider.ToString());
    for (const auto& Site : Sites)
        if (IsValid(Site.LinkedStorage) && Profile->IsFeatureEnabled(EOutpostFeature::LinkedStorage))
        {
            const auto* Carrier = IsValid(Site.Rift) ? Site.Rift->FindComponentByClass<UOutpostCarrierComponent>() : nullptr;
            if (Carrier && FVector::Dist(Site.LinkedStorage->GetActorLocation(),
                Carrier->GetDeckFrame().TransformPosition(FVector(0,0,-55.))) >= Profile->LinkedStorageRange)
                Errors.Add(TEXT("Unlink the container before reducing its supported range."));
        }
    for (const auto& Pair:SeatHolds)
        if (Pair.Value.Expires>FPlatformTime::Seconds() && Pair.Value.EquipmentClass.IsValid() &&
            !Profile->AcceptsPadOccupant(Pair.Value.Seat,Pair.Value.EquipmentClass->GetDefaultObject<AActor>()))
            Errors.Add(TEXT("Wait for the workshop reservation to finish."));
    for (const auto& Site:Sites)
        for (const auto& Socket:Site.Sockets)
            if ((Socket.Identity.IsBound() && !IsValid(Socket.Occupant) && !Profile->IsPadEnabled(Socket.SocketId)) ||
                (IsValid(Socket.Occupant) && !Profile->AcceptsPadOccupant(Socket.SocketId,Socket.Occupant)))
                Errors.Add(FString::Printf(TEXT("Remove the occupant from %s before changing its pad rules."),*Socket.SocketId.ToString()));
    VisitOutpostCarriers(GetWorld(),[&](UOutpostCarrierComponent* Carrier)
    {
        TArray<FString> BuildingErrors;
        Carrier->CanApplyProfile(Profile, BuildingErrors);
        Errors.Append(BuildingErrors);
    });
    if (!Errors.IsEmpty()) return false;
    if (bPreview) return true;
    TGuardValue<bool> Guard(ApplyingRules, true);
    FOutpostProfileSelection Selection;
    Selection.Capture(OwningProvider, *Profile);
    StoreBuildingSelection(Selection);
    if (bNotify) NotifySettingsCommitted();
    return true;
}

void AOutpostWorldState::StoreBuildingSelection(const FOutpostProfileSelection& Selection)
{
    BuildingSelection = Selection;
    EffectiveBuildingProfile = BuildingSelection.Materialize(this);
    UpdateConstructionBills();
    VisitOutpostCarriers(GetWorld(),[](UOutpostCarrierComponent* Carrier){ Carrier->RefreshFromSettings(); });
}

void AOutpostWorldState::NotifySettingsCommitted()
{
    ForceNetUpdate();
    OnSettingsChanged.Broadcast();
}

void AOutpostWorldState::RulesReplicated()
{
    if (!Started || BindingFailed || HasAuthority() || !BoundPlan.IsBound() ||
        ProviderState.Id.IsNone() || ProfileFingerprint.IsEmpty()) return;
    auto* Registry=GetWorld()->GetSubsystem<UOutpostProviderRegistry>();
    if (!Registry || !Registry->bBound)
    {
        FString Error;
        if (!BindProvider(Error)) { RefuseBinding(Error); return; }
        RestoreAdoptedBuildings();
    }
    if (!SupportsWorldPlan() || ProfileFingerprint!=UOutpostProviderLibrary::ActiveFingerprint(this))
    { RefuseBinding(TEXT("Outpost server rules changed to an incompatible profile.")); return; }
    EffectiveBuildingProfile = BuildingSelection.Materialize(this);
    UpdateConstructionBills();
    VisitOutpostCarriers(GetWorld(),[](UOutpostCarrierComponent* Carrier){ Carrier->RefreshFromSettings(); });
    UpdateSchematicTiers();
    UpdateNativeBills();
    Registry->Publish();
    OnSettingsChanged.Broadcast();
}

FOutpostSiteState& AOutpostWorldState::FindOrCreateCarrierSite(AFGBuildableTradingPost* Hub, AFGBuildableSpaceElevator* Rift)
{
    if (auto* Existing = Sites.FindByPredicate([&](const auto& Site)
        { return (Hub && Site.Hub == Hub) || (Rift && Site.Rift == Rift); }))
        return *Existing;
    auto* Site = Sites.FindByPredicate([&](const auto& Candidate)
    {
        return Candidate.HubSite == (Hub != nullptr) && !Candidate.FoundationIdentity.IsBound() &&
            !Candidate.HubIdentity.IsBound() && !Candidate.RiftIdentity.IsBound() && !Candidate.StorageIdentity.IsBound() &&
            !Candidate.Foundation && !IsValid(Candidate.Hub) && !IsValid(Candidate.Rift) && Candidate.Sockets.IsEmpty();
    });
    if (!Site)
    {
        Site = &Sites.AddDefaulted_GetRef();
        Site->Id = FGuid::NewGuid();
        Site->HubSite = Hub != nullptr;
    }
    Site->Hub = Hub;
    if (Rift && !Site->RiftIdentity.IsBound()) Site->Visual={};
    Site->Rift = Rift;
    Site->HubIdentity.Bind(Hub, GetWorld());
    Site->RiftIdentity.Bind(Rift, GetWorld());
    return *Site;
}

void AOutpostWorldState::BeginRiftDeployment(AFGBuildableSpaceElevator* Rift)
{
    if (!HasAuthority() || SaveSchema != 1 || !IsValid(Rift) || FindRiftVisual(Rift)) return;
    auto& Site = FindOrCreateCarrierSite(nullptr, Rift);
    Site.bRiftLoaded = true;
    Site.Visual = {};
    Site.Visual.ToStage = 1;
    // Give the carrier's half-second refresh a chance to present frame zero.
    Site.Visual.StartServerSeconds = OutpostServerSeconds(GetWorld()) + 1.f;
    ++Site.Visual.Serial;
    ForceNetUpdate();
}

const FOutpostVisualState* AOutpostWorldState::FindRiftVisual(const AFGBuildableSpaceElevator* Rift) const
{
    const auto* Site = Sites.FindByPredicate([Rift](const auto& Candidate) { return Candidate.Rift == Rift; });
    return Site ? &Site->Visual : nullptr;
}

void AOutpostWorldState::ReconcileRift(UOutpostCarrierComponent& Carrier)
{
    auto* Rift=Cast<AFGBuildableSpaceElevator>(Carrier.GetOwner());
    if (!Rift || Carrier.IsBeingRemoved() || !SupportsWorldPlan()) return;
    auto* Site=Sites.FindByPredicate([Rift](const auto& S){return S.Rift==Rift;});
    if (!Site || !Site->Visual.Serial) return;
    auto& V=Site->Visual;
    if (!Carrier.Shell)
    {
        Carrier.Shell=MakeShared<FOutpostShell>();
        // Re-check the saved body against occupants that may have loaded
        // before the structure. Do not rebuild an unsafe body around them.
        if (HasAuthority() && V.Settlement.Installed>=0)
        {
            FString Blocker;
            if (!FOutpostShell::Clear(*Rift,V.Settlement.Installed,INDEX_NONE,Blocker,true))
            {
                V.Settlement.Pending=V.Settlement.Installed;
                V.Settlement.Installed=INDEX_NONE;
                V.Settlement.Obstruction=Blocker;
                ++V.Settlement.Revision;
                ForceNetUpdate();
            }
        }
    }
    if (HasAuthority() && !V.PlayingRequestedMovement)
    {
        const float End=V.StartServerSeconds+FMath::Max(0.f,AOutpostDisplay::StageEnd(V.ToStage)-AOutpostDisplay::StageEnd(V.FromStage));
        const float Delay=End-OutpostServerSeconds(GetWorld());
        auto& Timers=GetWorld()->GetTimerManager();
        if (Delay>0.f)
        {
            // Always re-read the site on expiry. Superseded targets never commit.
            if (!Timers.IsTimerActive(Carrier.SettlementTimer) ||
                !FMath::IsNearlyEqual(Timers.GetTimerRemaining(Carrier.SettlementTimer),Delay,.04f))
                Timers.SetTimer(Carrier.SettlementTimer,&Carrier,&UOutpostCarrierComponent::RefreshBody,Delay+.01f,false);
            // A loaded mid-transition site already has a saved installed pose.
            // Never synthesize a temporary target from an order clip.
            if (V.Settlement.Installed==INDEX_NONE && V.Settlement.Pending==INDEX_NONE && V.FromStage==0)
                if (OutpostSettle(*Rift,V.Settlement,0)) ForceNetUpdate();
        }
        else if (V.Settlement.Pending==INDEX_NONE || !Timers.IsTimerActive(Carrier.SettlementTimer))
        {
            if (OutpostSettle(*Rift,V.Settlement,V.ToStage)) ForceNetUpdate();
            if (V.Settlement.Pending!=INDEX_NONE)
                Timers.SetTimer(Carrier.SettlementTimer,&Carrier,&UOutpostCarrierComponent::RefreshBody,2.f,false);
        }
    }
    Carrier.Shell->Sync(*Rift,V.Settlement);
}

int32 AOutpostWorldState::RiftTarget(int32 CustomStage,int32 FallbackStage) const
{
    if (UOutpostProviderLibrary::Control(this,false)!=EOutpostControl::Native)
        return FMath::Max(1,CustomStage);
    auto* Phases=AFGGamePhaseManager::Get(GetWorld());
    if (Phases && Phases->GetGameIsCompleted()) return 8;
    const int32 Native=Phases?OutpostNativeVisualStage(Phases->GetCurrentGamePhase()):INDEX_NONE;
    return FMath::Max(CustomStage,Native==INDEX_NONE?FMath::Max(1,FallbackStage):Native);
}

bool AOutpostWorldState::DiscoveryDue()
{
    const double Now=GetWorld()->GetTimeSeconds();
    if (!DiscoveryPending && Now<NextDiscovery) return false;
    DiscoveryPending=false;
    NextDiscovery=Now+10.;
    return true;
}

void AOutpostWorldState::Refresh()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_WorldRefresh);
    if (SaveSchema != 1 || !SupportsWorldPlan()) return;
    AdoptedBuildings.RemoveAll([](const auto& Building){return !IsValid(Building) || Building->GetIsDismantled();});
    RestoreAdoptedBuildings();
    if (!PhaseDelegateBound)
        if (auto* Phases = AFGGamePhaseManager::Get(GetWorld()))
        {
            UpdateSchematicTiers();
            UpdateNativeBills();
            UpdateConstructionBills();
            LastNativePhase = Phases->GetCurrentGamePhase();
            Phases->mOnCurrentGamePhaseUpdated.AddUniqueDynamic(this, &AOutpostWorldState::NativePhaseChanged);
            PhaseDelegateBound = true;
        }
    for (auto& Site:Sites)
    {
        ReconcileSiteActors(Site);
        if (IsValid(Site.Hub)) Site.HubSite=true;
        const auto* Carrier = IsValid(Site.Rift) ? Site.Rift->FindComponentByClass<UOutpostCarrierComponent>() : nullptr;
        const bool Removed = (Carrier && Carrier->WasDismantled()) || ReconcileActor(Site.RiftIdentity, Site.Rift, GetWorld());
        const float Now = OutpostServerSeconds(GetWorld());
        if (Removed)
        {
            if (Site.Visual.PlayingRequestedMovement)
                PendingRiftMovements.Add(Site.Visual.ToStage);
            PendingRiftMovements.Append(MoveTemp(Site.Visual.RequestedMovements));
            Site.Visual.RequestedMovements.Reset();
            Site.Visual.PlayingRequestedMovement=false;
            Site.Rift = nullptr;
            Site.LinkedStorage = nullptr;
            Site.RiftIdentity = {};
            Site.StorageIdentity = {};
            Site.bRiftLoaded = false;
        }
        else if (IsValid(Site.Rift) != Site.bRiftLoaded)
        {
            if (Site.bRiftLoaded)
                Site.Visual.SavedElapsed = FMath::Clamp(Now - Site.Visual.StartServerSeconds, 0.f,
                    FMath::Max(0.f, AOutpostDisplay::StageEnd(Site.Visual.ToStage) - AOutpostDisplay::StageEnd(Site.Visual.FromStage)));
            else Site.Visual.StartServerSeconds = Now - Site.Visual.SavedElapsed;
            Site.bRiftLoaded = IsValid(Site.Rift);
        }
    }
    const auto Visit=[this](AFGBuildable* Building)
    {
        const auto* Carrier=Building->FindComponentByClass<UOutpostCarrierComponent>();
        if (Carrier && !Carrier->IsBeingRemoved() && !Building->GetIsDismantled())
            FindOrCreateCarrierSite(Cast<AFGBuildableTradingPost>(Building),Cast<AFGBuildableSpaceElevator>(Building));
    };
    if (DiscoveryDue())
    {
        TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_CarrierDiscovery);
        for (TActorIterator<AFGBuildableTradingPost> It(GetWorld()); It; ++It) Visit(*It);
        for (TActorIterator<AFGBuildableSpaceElevator> It(GetWorld()); It; ++It) Visit(*It);
    }
    for (auto& Site : Sites)
    {
        if (Site.RiftIdentity.IsBound() && !IsValid(Site.Rift)) continue;
        CollectLinkedDelivery(Site);
        const float Now=OutpostServerSeconds(GetWorld());
        auto& Visual=Site.Visual;
        const float Duration=AOutpostDisplay::StageEnd(Visual.ToStage)-AOutpostDisplay::StageEnd(Visual.FromStage);
        const bool MotionFinished=Now-Visual.StartServerSeconds>=Duration;
        int32 Desired=0;
        if (IsValid(Site.Rift))
        {
            Desired=RiftTarget(CustomVisualStage,Visual.ToStage);
            Visual.RequestedMovements.Append(MoveTemp(PendingRiftMovements));
            PendingRiftMovements.Reset();
            if (!MotionFinished && (Visual.PlayingRequestedMovement ||
                (Visual.FromStage == 0 && Visual.ToStage == 1))) continue;
            if (Visual.Serial == 0)
            {
                // A discovered carrier (adoption or a legacy save) begins at its current phase pose.
                Visual.FromStage = Visual.ToStage = Desired;
                Visual.StartServerSeconds = Now;
                ++Visual.Serial;
                ForceNetUpdate();
            }
            if (MotionFinished && !Visual.RequestedMovements.IsEmpty())
            {
                const int32 Next=FMath::Clamp(Visual.RequestedMovements[0],1,8);
                Visual.RequestedMovements.RemoveAt(0);
                Visual.FromStage=Next-1;
                Visual.ToStage=Next;
                Visual.StartServerSeconds=Now;
                Visual.SavedElapsed=0.f;
                Visual.PlayingRequestedMovement=true;
                ++Visual.Serial;
                continue;
            }
        }
        if (Visual.PlayingRequestedMovement)
        {
            Visual.PlayingRequestedMovement=false;
            Visual.FromStage=Visual.ToStage=Desired;
            Visual.StartServerSeconds=Now;
            Visual.SavedElapsed=0.f;
            ++Visual.Serial;
        }
        else if (MotionFinished) Visual.FromStage=Visual.ToStage;
        if (Desired!=Site.Visual.ToStage)
        {
            if (Desired<Site.Visual.FromStage) Site.Visual.FromStage=Desired;
            if (Site.Visual.FromStage==Site.Visual.ToStage || Desired==0) Site.Visual.StartServerSeconds=Now;
            Site.Visual.ToStage=Desired; Site.Visual.SavedElapsed=0; ++Site.Visual.Serial;
            ForceNetUpdate();
        }
    }
}

void AOutpostWorldState::RefreshCombinedSites()
{
    if (!HasAuthority() || SaveSchema != 1 || !GetWorld() || !SupportsWorldPlan()) return;
    for (auto& Site : Sites) ReconcileSiteActors(Site);
    if (!DiscoveryDue()) return;
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_CombinedDiscovery);
    for (TActorIterator<AOutpostCampaignFoundation> It(GetWorld()); It; ++It)
    {
        if (It->GetIsDismantled() || !IsValid(It->SharedSite) || It->SharedSite->IsRetired() || MountSiteFor(*It).IsValid()) continue;
        auto& Site = Sites.AddDefaulted_GetRef();
        Site.Id = FGuid::NewGuid();
        Site.Foundation = *It;
        Site.FoundationIdentity.Bind(*It, GetWorld());
        ForceNetUpdate();
    }
}

bool AOutpostWorldState::SetLinkedStorage(FGuid SiteId, AFGBuildableStorage* Storage, TArray<FString>& Errors)
{
    Errors.Reset();
    if (!HasAuthority() || SaveSchema != 1) Errors.Add(TEXT("Storage links require the server and a supported save format."));
    auto* Site = Sites.FindByPredicate([&](const auto& Candidate) { return Candidate.Id == SiteId; });
    if (!Site || !IsValid(Site->Rift)) Errors.Add(TEXT("Choose a built Rift site."));
    const auto* Profile = GetBuildingProfile();
    if (Storage && (!Profile || !Profile->IsFeatureEnabled(EOutpostFeature::LinkedStorage))) Errors.Add(TEXT("Linked delivery is disabled."));
    if (Storage && Site && Site->Rift && Profile)
    {
        const auto* Carrier = Site->Rift->FindComponentByClass<UOutpostCarrierComponent>();
        if (!Carrier || !FOutpostDelivery::LinkedInventory(GetWorld(), Storage,
            Carrier->GetDeckFrame().TransformPosition(FVector(0,0,-55.)), Profile->LinkedStorageRange))
            Errors.Add(TEXT("Choose an available storage container within the configured link range."));
    }
    if (!Errors.IsEmpty()) return false;
    FOutpostActorBinding NewLink;
    if (Storage && Site->LinkedStorage == Storage && Site->StorageIdentity.Matches(Storage, GetWorld())) return true;
    if (Storage && !NewLink.Bind(Storage, GetWorld())) return false;
    Site->LinkedStorage = Storage;
    Site->StorageIdentity = MoveTemp(NewLink);
    ForceNetUpdate();
    return true;
}

void AOutpostWorldState::CollectLinkedDelivery(FOutpostSiteState& Site)
{
    const auto* Profile = GetBuildingProfile();
    auto* Storage = Cast<AFGBuildableStorage>(Site.LinkedStorage);
    auto* Rift = Site.Rift.Get();
    auto* Carrier = IsValid(Rift) ? Rift->FindComponentByClass<UOutpostCarrierComponent>() : nullptr;
    if (!Profile || !Profile->IsFeatureEnabled(EOutpostFeature::LinkedStorage) || !Carrier
        || UOutpostProviderLibrary::Control(this,false)!=EOutpostControl::Native) return;
    auto* Inventory = FOutpostDelivery::LinkedInventory(GetWorld(), Storage,
        Carrier->GetDeckFrame().TransformPosition(FVector(0,0,-55.)), Profile->LinkedStorageRange);
    auto* Phases = AFGGamePhaseManager::Get(GetWorld());
    if (!Phases || !Inventory) return;
    auto* Expected = Phases->GetTargetGamePhase();
    TArray<FRemainingPhaseCost> Due;
    Phases->GetRemainingPhaseCosts(Due);
    TGuardValue<bool> Guard(Carrier->LinkedDeliveryInProgress, true);
    for (const auto& Row : Due)
    {
        if (Row.RemainingCost <= 0) continue;
        FOutpostDelivery::PayNative(Rift, Inventory, Expected, Row.ItemClass);
    }
}

void AOutpostWorldState::NativePhaseChanged(UFGGamePhase* Phase, bool SuppressNarrative)
{
    if (!HasAuthority() || !Phase || Phase == LastNativePhase) return;
    LastNativePhase = Phase;
    if (CommittedNativePhases.Contains(Phase)) return;
    CommittedNativePhases.Add(Phase);
    ++CommitSerial;
    ForceNetUpdate();
    OnNativePhaseCommitted.Broadcast(CommitSerial, Phase);
}

bool AOutpostWorldState::GetSockets(FGuid SiteId, TArray<FOutpostAnchor>& WorldAnchors) const
{
    WorldAnchors.Reset();
    const auto* Site = Sites.FindByPredicate([&](const auto& Candidate) { return Candidate.Id == SiteId; });
    const auto* Carrier = Site && IsValid(Site->Hub) ? Site->Hub->FindComponentByClass<UOutpostCarrierComponent>() : nullptr;
    const auto* Foundation = Site ? Site->Foundation.Get() : nullptr;
    const bool Combined = IsValid(Foundation) && !Foundation->GetIsDismantled() &&
        !Foundation->SharedSite->IsRetired();
    if (!Combined && (!Carrier || Carrier->IsBeingRemoved())) return false;
    const FTransform Deck = Combined ? Foundation->DeckFrame->GetComponentTransform() : Carrier->GetDeckFrame();
    WorldAnchors = UOutpostLayoutLibrary::GetEquipmentAnchors();
    if (const auto* Profile=GetBuildingProfile())
        WorldAnchors.RemoveAll([Profile](const FOutpostAnchor& Anchor){return !Profile->IsPadEnabled(Anchor.Id);});
    for (auto& Anchor : WorldAnchors)
        Anchor.LocalTransform = UOutpostLayoutLibrary::ToWorld(Anchor, Deck);
    return true;
}

bool AOutpostWorldState::ReserveSocket(FGuid SiteId, FName SocketId, FName ProviderId, AActor* Occupant,
    FTransform& WorldTransform, TArray<FString>& Errors)
{
    Errors.Reset();
    if (!HasAuthority()) Errors.Add(TEXT("Socket reservation requires the server."));
    if (!ProviderVersions.Contains(ProviderId)) Errors.Add(TEXT("Unknown socket provider."));
    if (!IsValid(Occupant) || Occupant->GetWorld() != GetWorld()) Errors.Add(TEXT("Occupant must belong to this world."));
    else if (!Occupant->GetClass()->ImplementsInterface(UFGSaveInterface::StaticClass())
        || !IFGSaveInterface::Execute_ShouldSave(Occupant))
        Errors.Add(TEXT("The supplying mod must save its socket occupant."));
    auto* Site = Sites.FindByPredicate([&](const auto& Candidate) { return Candidate.Id == SiteId; });
    for (const auto& Pair : SeatHolds)
        if (Pair.Value.Site == SiteId && Pair.Value.Seat == SocketId && Pair.Value.Host.IsValid() &&
            Pair.Value.Requester.IsValid() && Pair.Value.Expires > FPlatformTime::Seconds())
            Errors.Add(TEXT("Another placement holds this socket."));
    TArray<FOutpostAnchor> Anchors;
    if (!Site || !GetSockets(SiteId, Anchors)) Errors.Add(TEXT("Unknown Outpost site."));
    const auto* Anchor = Anchors.FindByPredicate([&](const auto& Candidate) { return Candidate.Id == SocketId; });
    if (!Anchor) Errors.Add(TEXT("Unknown or disabled workshop socket."));
    else if (const auto* Profile=GetBuildingProfile(); Profile && !Profile->AcceptsPadOccupant(SocketId,Occupant))
        Errors.Add(TEXT("That machine is not permitted on the selected workshop pad."));
    if (Site)
    {
        if (const auto* Existing = Site->Sockets.FindByPredicate([&](const auto& Socket) { return Socket.SocketId == SocketId; }))
            if ((Existing->Occupant != Occupant && !Existing->Identity.Matches(Occupant, GetWorld())) ||
                Existing->ProviderId != ProviderId) Errors.Add(TEXT("Socket is reserved for another saved occupant."));
        for (const auto& OtherSite : Sites)
            for (const auto& Socket : OtherSite.Sockets)
                if ((Socket.Occupant == Occupant || Socket.Identity.Matches(Occupant, GetWorld())) &&
                    (OtherSite.Id != SiteId || Socket.SocketId != SocketId))
                    Errors.Add(TEXT("Occupant already owns a different socket."));
    }
    if (!Errors.IsEmpty()) return false;
    WorldTransform = Anchor->LocalTransform;
    if (!Site->Sockets.ContainsByPredicate([&](const auto& Socket) { return Socket.SocketId == SocketId; }))
    {
        FOutpostSocketOccupancy Socket; Socket.SocketId = SocketId; Socket.ProviderId = ProviderId; Socket.Occupant = Occupant;
        if (!Socket.Identity.Bind(Occupant, GetWorld())) return false;
        Site->Sockets.Add(Socket);
        ForceNetUpdate();
    }
    return true;
}

bool AOutpostWorldState::ReleaseSocket(FGuid SiteId, FName SocketId, AActor* Occupant)
{
    if (!HasAuthority() || !IsValid(Occupant)) return false;
    auto* Site = Sites.FindByPredicate([&](const auto& Candidate) { return Candidate.Id == SiteId; });
    if (!Site) return false;
    const int32 Removed = Site->Sockets.RemoveAll([&](const auto& Socket)
        { return Socket.SocketId == SocketId && (Socket.Occupant == Occupant || Socket.Identity.Matches(Occupant, GetWorld())); });
    if (Removed) ForceNetUpdate();
    return Removed > 0;
}

FGuid AOutpostWorldState::MountSiteFor(const AActor* SiteActor) const
{
    if (!SiteActor) return {};
    const auto* Site = Sites.FindByPredicate([SiteActor](const auto& Candidate)
    {
        return Candidate.Hub.Get() == SiteActor || Candidate.Foundation.Get() == SiteActor;
    });
    return Site ? Site->Id : FGuid();
}

TArray<FOutpostSeat> AOutpostWorldState::QueryMountSeats(const AActor* SiteActor) const
{
    const FGuid Id = MountSiteFor(SiteActor);
    const auto* Site = Sites.FindByPredicate([Id](const auto& Candidate) { return Candidate.Id == Id; });
    TArray<FOutpostAnchor> Anchors;
    TArray<FOutpostSeat> Seats;
    if (!Site || !GetSockets(Id, Anchors)) return Seats;
    for (const auto& Anchor : Anchors)
    {
        auto& Seat = Seats.AddDefaulted_GetRef();
        Seat.Id = Anchor.Id;
        Seat.WorldFrame = Anchor.LocalTransform;
        Seat.LocalClearance = FBox(FVector(-250., -250., -7.), FVector(250., 250., 600.));
        if (const auto* Slot = Site->Sockets.FindByPredicate(
            [&](const auto& Occupancy) { return Occupancy.SocketId == Anchor.Id; }))
        {
            Seat.Occupant = Slot->Occupant;
            Seat.bReserved = true;
        }
    }
    return Seats;
}

bool AOutpostWorldState::HoldMountSeat(AActor* SiteActor, const FOutpostMountRequest& Request,
                                      FGuid& Token, FText& Failure)
{
    Token.Invalidate();
    Failure = FText::GetEmpty();
    const auto Reject = [&Failure](const FText& Reason) { Failure = Reason; return false; };
    if (!HasAuthority() || SaveSchema != 1 || !IsValid(SiteActor) || !IsValid(Request.Requester) ||
        Request.Requester->GetWorld() != GetWorld() || !Request.EquipmentClass ||
        !Request.EquipmentClass->ImplementsInterface(UFGSaveInterface::StaticClass()))
        return Reject(NSLOCTEXT("FactoryOutpost", "InvalidMount", "A server placement and saveable equipment are required."));
    const auto Seats = QueryMountSeats(SiteActor);
    const auto* Seat = Seats.FindByPredicate([&](const auto& Entry) { return Entry.Id == Request.Seat; });
    if (!Seat || Seat->bReserved || IsValid(Seat->Occupant))
        return Reject(NSLOCTEXT("FactoryOutpost", "SeatUnavailable", "The selected pad is unavailable."));
    const auto& Bounds = Request.RequiredClearance;
    if (!Bounds.IsValid || Bounds.Min.ContainsNaN() || Bounds.Max.ContainsNaN() ||
        Bounds.Min.X > Bounds.Max.X || Bounds.Min.Y > Bounds.Max.Y || Bounds.Min.Z > Bounds.Max.Z ||
        !Seat->LocalClearance.IsInsideOrOn(Bounds.Min) ||
        !Seat->LocalClearance.IsInsideOrOn(Bounds.Max) ||
        FVector::DistSquared(Request.Requester->GetActorLocation(), Seat->WorldFrame.GetLocation()) > FMath::Square(3500.))
        return Reject(NSLOCTEXT("FactoryOutpost", "SeatFit", "The equipment does not fit or the player is out of range."));
    if (const auto* Rules = GetBuildingProfile(); Rules &&
        !Rules->AcceptsPadOccupant(Request.Seat, Request.EquipmentClass->GetDefaultObject<AActor>()))
        return Reject(NSLOCTEXT("FactoryOutpost", "SeatClass", "This pad excludes the selected equipment."));
    const double Now = FPlatformTime::Seconds();
    const FGuid Site = MountSiteFor(SiteActor);
    for (auto It = SeatHolds.CreateIterator(); It; ++It)
    {
        const FSeatHold& Hold = It.Value();
        if (Hold.Expires <= Now || !Hold.Host.IsValid() || !Hold.Requester.IsValid())
            It.RemoveCurrent();
        else if (Hold.Site == Site && Hold.Seat == Request.Seat)
            return Reject(NSLOCTEXT("FactoryOutpost", "SeatHeld", "Another placement holds this pad."));
    }
    Token = FGuid::NewGuid();
    SeatHolds.Add(Token, FSeatHold{Site, Request.Seat, SiteActor, Request.Requester.Get(),
        Request.EquipmentClass.Get(), Now + 5.});
    return true;
}

bool AOutpostWorldState::CommitMountSeat(AActor* SiteActor, FGuid Token, AActor* Equipment)
{
    const auto* Pending = SeatHolds.Find(Token);
    if (!HasAuthority() || !Pending || Pending->Host.Get() != SiteActor) return false;
    const FSeatHold Hold = *Pending;
    SeatHolds.Remove(Token);
    if (!Hold.Requester.IsValid() || Hold.Expires <= FPlatformTime::Seconds() ||
        Hold.Site != MountSiteFor(SiteActor) || !IsValid(Equipment) || Equipment->GetClass() != Hold.EquipmentClass.Get())
        return false;
    const auto Seats = QueryMountSeats(SiteActor);
    const auto* Seat = Seats.FindByPredicate([&](const auto& Entry) { return Entry.Id == Hold.Seat; });
    if (!Seat || !Equipment->GetActorLocation().Equals(Seat->WorldFrame.GetLocation(), 5.)) return false;
    const FString Package = Equipment->GetClass()->GetOutermost()->GetName();
    const FName Provider = FPackageName::GetPackageMountPoint(Package);
    const FName OwnerId = Provider == TEXT("Script") ? FName(*FPackageName::GetShortName(Package)) : Provider;
    TArray<FString> Errors;
    if (!ProviderVersions.Contains(OwnerId) && !RegisterProvider(OwnerId, 1, Errors)) return false;
    FTransform Mount;
    return ReserveSocket(Hold.Site, Hold.Seat, OwnerId, Equipment, Mount, Errors);
}

void AOutpostWorldState::CancelMountSeat(const AActor* SiteActor, FGuid Token)
{
    if (!HasAuthority()) return;
    if (const auto* Hold = SeatHolds.Find(Token); Hold && Hold->Host.Get() == SiteActor) SeatHolds.Remove(Token);
}

void AOutpostWorldState::RetireMountSite(const AActor* SiteActor)
{
    if (!HasAuthority() || !SiteActor) return;
    const auto Id = MountSiteFor(SiteActor);
    for (auto It = SeatHolds.CreateIterator(); It; ++It)
        if (It.Value().Site == Id) It.RemoveCurrent();
    if (auto* Site = Sites.FindByPredicate([Id](const auto& Candidate) { return Candidate.Id == Id; }))
    {
        Site->Sockets.Reset();
        Site->Hub = nullptr;
        Site->HubIdentity = {};
        Site->Foundation = nullptr;
        Site->FoundationIdentity = {};
        ForceNetUpdate();
    }
}
