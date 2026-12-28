#include "OutpostProviderRegistry.h"
#include "OutpostPolicy.h"
#include "OutpostProfileRules.h"
#include "OutpostRegistrySettings.h"
#include "OutpostWorldState.h"
#include "OutpostWorldSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "FGGamePhase.h"
#include "FGSchematic.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/SecureHash.h"
#include "Module/GameWorldModule.h"

namespace OutpostPolicy
{
static const FName VanillaId(TEXT("FactoryOutpost.Profile.Vanilla"));
static const FName OwnerId(TEXT("FactoryOutpost"));

static FFactoryProvider Pack(FName Plugin,FName Id)
{
    FFactoryProvider P;
    P.Pack.Id=Id;
    P.Pack.Plugin=Plugin;
    P.Pack.AssetRoot=TEXT("/")+Plugin.ToString();
    P.Pack.Contract.Id=TEXT("FactoryParts.WorldPlan");
    return P;
}

static UOutpostProfile* CopyDomain(UObject* Outer,const UOutpostProfile* Source,FName Name)
{
    return Source?DuplicateObject<UOutpostProfile>(Source,Outer,Name):nullptr;
}

static FString DecisionError(const OutpostRules::Decision& Decision)
{
    switch (Decision.Reason)
    {
    case OutpostRules::Fault::Duplicate: return TEXT("Duplicate Outpost profile");
    case OutpostRules::Fault::Competing: return TEXT("Competing Outpost replacements");
    case OutpostRules::Fault::Missing: return TEXT("Missing required Outpost replacement");
    case OutpostRules::Fault::Base: return TEXT("Wrong base profile or revision");
    case OutpostRules::Fault::Permission: return TEXT("Extension is not allowed by this base");
    default: return TEXT("Outpost profile conflict");
    }
}
}

bool UOutpostProviderRegistry::Reject(const FString& Reason,FString& Error)
{
    Error=Reason;
    Errors.AddUnique(Reason);
    UE_LOG(LogTemp,Error,TEXT("Factory Outpost provider: %s"),*Reason);
    return false;
}

bool UOutpostProviderRegistry::Validate(const UOutpostProfileAsset* A,FString& Error) const
{
    using namespace OutpostPolicy;
    Error.Reset();
    const auto Invalid=[&](const TCHAR* Why){ Error=Why; return false; };
    if (!A || A->Schema!=1 || A->ApiMajor!=ApiMajor || A->MinApiMinor<0 ||
        A->MinApiMinor>ApiMinor || A->ContentRevision<1) return Invalid(TEXT("Unsupported Outpost schema, API or revision."));
    if (!SafeId(A->Plugin) || !SafeId(A->ProfileId) || !SafeId(A->ProviderId) ||
        !Owns(A->Plugin,A->ProfileId) || !Owns(A->Plugin,A->ProviderId) || A->ProfileId==VanillaId ||
        A->Plugin==OwnerId || (!A->Campaign.IsNone() && !SafeId(A->Campaign)))
        return Invalid(TEXT("Use stable owner-qualified provider and profile IDs."));
    if (!StaticEnum<EOutpostProfileMode>()->IsValidEnumValue(int64(A->Mode)) ||
        A->Settings.Num()>256 || A->Guide.Num()>1024 || A->Grants.Num()>256 || A->Requirements.Num()>128)
        return Invalid(TEXT("Invalid profile mode or manifest limits."));
    const bool Ext=A->Mode==EOutpostProfileMode::Extend;
    if (Ext && (!SafeId(A->BaseProfileId) || A->ProfileId==A->BaseProfileId || A->BaseRevision<1 ||
        !A->AllowedExtensions.IsEmpty() || !A->Grants.IsEmpty() || A->CombinedSite ||
        A->HubControl!=EOutpostControl::Native || A->RiftControl!=EOutpostControl::Native ||
        !A->Rebalance.IsEmpty() || !A->Guide.IsEmpty() || !A->Track.IsNone() || A->Building ||
        (A->Progression && (!A->Progression->NativeBills.IsEmpty() || !A->Progression->Tiers.IsEmpty() ||
            !A->Progression->Inputs.IsEmpty() || !A->Progression->Pads.IsEmpty() ||
            !A->Progression->Features.IsEmpty() || !A->Progression->ConstructionBills.IsEmpty()))))
        return Invalid(TEXT("Extensions require a pinned base and may add orders or authorized field edits only."));
    if (!Ext && !A->BaseProfileId.IsNone()) return Invalid(TEXT("A replacement cannot also extend another profile."));
    if (!A->Building && (!A->Progression || (Ext && A->Progression->Orders.IsEmpty())) &&
        !A->ReadSettingsPatch && A->Settings.IsEmpty()) return Invalid(TEXT("Empty Outpost request."));
    for (const auto* P:{A->Building.Get(),A->Progression.Get()})
        if (P && (!SafeId(P->Id) || !Owns(A->Plugin,P->Id) || P->ApiVersion!=1 || P->DefinitionVersion<1))
            return Invalid(TEXT("Invalid hardware or progression owner, API or revision."));
    if (A->Progression) for (const auto& O:A->Progression->Orders)
        if (!SafeId(O.Id) || !Owns(A->Plugin,O.Id)) return Invalid(TEXT("Foreign order ID."));
    TSet<FName> Allowed;
    for (FName Id:A->AllowedExtensions)
    {
        if (!SafeId(Id) || Id==A->ProfileId || Allowed.Contains(Id)) return Invalid(TEXT("Invalid extension allow-list."));
        Allowed.Add(Id);
    }
    for (const auto& G:A->Grants)
        if (!Allowed.Contains(G.ProfileId) || G.Fields.IsEmpty() || G.Targets.IsEmpty() || G.Targets.Contains(NAME_None))
            return Invalid(TEXT("Extension grants require an allowed profile, fields and exact targets."));
    for (const auto& Row:A->Guide)
        if (!Owns(A->ProfileId,Row.Id) || A->Track.IsNone() || Row.Track!=A->Track ||
            !Row.Handler.IsNone() || !Row.Target.IsNone() || !Row.Field.IsNone() || !Row.Layout.IsNone() ||
            !Row.PhysicalPorts.IsEmpty() || !Row.RequiredPorts.IsEmpty())
            return Invalid(TEXT("A profile guide must contain only data rows in the profile namespace."));
    return true;
}

bool UOutpostProviderRegistry::RegisterProfile(UGameWorldModule* Source,UOutpostProfileAsset* Asset,FString& Error)
{
    return Queue(IsValid(Source) && Source->GetWorld()==GetWorld()?Source->GetOwnerModReference():NAME_None,
        Asset,EOutpostProfileMode::Replace,Error);
}

bool UOutpostProviderRegistry::RegisterExtension(UGameWorldModule* Source,UOutpostProfileAsset* Asset,FString& Error)
{
    return Queue(IsValid(Source) && Source->GetWorld()==GetWorld()?Source->GetOwnerModReference():NAME_None,
        Asset,EOutpostProfileMode::Extend,Error);
}

bool UOutpostProviderRegistry::EnsureResolver(FString& Error)
{
    if (bResolver) return true;
    auto* Coordinator=GetWorld()->GetSubsystem<UFactoryWorldPlan>();
    if (!Coordinator) return Reject(TEXT("FactoryParts is unavailable."),Error);
    // An optional pack keeps the v1 layout and unmodified world stamps stable.
    auto Provider=OutpostPolicy::Pack(OutpostPolicy::OwnerId,TEXT("FactoryOutpost.Profiles"));
    Provider.Pack.Requirements.AddDefaulted_GetRef().Id=TEXT("FactoryOutpost.Sites");
    auto& Row=Provider.Definitions.AddDefaulted_GetRef();
    Row.Id=TEXT("FactoryOutpost.Profiles.Resolve");
    Row.Handler=TEXT("FactoryOutpost.Resolve");
    Row.Layout=TEXT("FactoryOutpost.Layout.Rift");
    Row.bEntry=true;
    FFactoryHandler Handler;
    Handler.Id=Row.Handler;
    Handler.Owner=OutpostPolicy::OwnerId;
    const TWeakObjectPtr<UOutpostProviderRegistry> Weak(this);
    Handler.Prepare=[Weak,Coordinator](const auto&,FString& Why)
    {
        return Weak.IsValid() && Coordinator->GetPlan() && Weak->Prepare(*Coordinator->GetPlan(),Why);
    };
    Handler.Apply=[Weak](const auto&,FString& Why)
    {
        return Weak.IsValid() && Weak->Arm(Weak->Pending,Weak->State,Why);
    };
    Handler.Undo=[Weak](const auto&){ if (Weak.IsValid()) Weak->Undo(); };
    if (!Coordinator->RegisterProvider(Provider,Error) || !Coordinator->RegisterHandler(MoveTemp(Handler),Error))
        return Reject(TEXT("Resolver registration failed. ")+Error,Error);
    bResolver=true;
    return true;
}

bool UOutpostProviderRegistry::Queue(FName Owner,UOutpostProfileAsset* Asset,EOutpostProfileMode Expected,FString& Error)
{
    Error.Reset();
    auto* Coordinator=GetWorld()->GetSubsystem<UFactoryWorldPlan>();
    if (!Coordinator || bClosed || Coordinator->GetPlan())
    { Error=TEXT("Outpost registration has closed."); return false; }
    if (Asset && Asset->Campaign!=UFactoryWorldPlan::StartupSelection()) return true;
    if (!EnsureResolver(Error)) return false;
    if (!Asset || Owner.IsNone() || Owner!=Asset->Plugin || Asset->Mode!=Expected ||
        !IPluginManager::Get().FindEnabledPlugin(Owner.ToString()) ||
        (!Asset->HasAnyFlags(RF_Transient) && !OutpostPolicy::InPlugin(*Asset,Owner)))
        return Reject(TEXT("Outpost registration needs a matching module, owner, mount and mode."),Error);
    if (Sources.Contains(Asset)) return true;
    FString Why;
    if (!Validate(Asset,Why)) return Reject(Asset->ProfileId.ToString()+TEXT(" / ")+Why,Error);
    for (const auto& Existing:Requests)
        if (Existing->ProfileId==Asset->ProfileId)
            return Reject(TEXT("Duplicate Outpost profile ID ")+Asset->ProfileId.ToString(),Error);

    // Snapshot both domains, even when their data assets live outside the
    // manifest. Register structural requirements before the common Freeze.
    auto* A=DuplicateObject<UOutpostProfileAsset>(Asset,this,
        MakeUniqueObjectName(this,UOutpostProfileAsset::StaticClass(),TEXT("OutpostRequest")));
    A->ClearFlags(RF_Public|RF_Standalone);
    A->SetFlags(RF_Transient);
    A->Building=OutpostPolicy::CopyDomain(A,Asset->Building,TEXT("BuildingSnapshot"));
    A->Progression=OutpostPolicy::CopyDomain(A,Asset->Progression,TEXT("ProgressionSnapshot"));
    if (A->ReadSettingsPatch && !OutpostPolicy::LoadSettings(*A,Why))
        return Reject(A->ProfileId.ToString()+TEXT(" / ")+Why,Error);
    if (A->Settings.Num()>256) return Reject(TEXT("More than 256 Outpost settings."),Error);
    auto Provider=OutpostPolicy::Pack(Owner,A->ProfileId);
    Provider.ExtendsCampaign=A->Campaign;
    Provider.Pack.ContentRevision=A->ContentRevision;
    Provider.Pack.Requirements=A->Requirements;
    Provider.Pack.Requirements.AddDefaulted_GetRef().Id=TEXT("FactoryOutpost.Sites");
    Provider.Definitions=A->Guide;
    auto& Marker=Provider.Definitions.AddDefaulted_GetRef();
    Marker.Id=FName(*(A->ProfileId.ToString()+TEXT(".OutpostBinding")));
    Marker.StructuralRevision=A->ContentRevision;
    Marker.Requires.Add(TEXT("FactoryOutpost.Profiles.Resolve"));
    if (!Coordinator->RegisterProvider(Provider,Why)) return Reject(Why,Error);
    Sources.Add(Asset);
    Requests.Add(A);
    return true;
}

void UOutpostProviderRegistry::Collect(FString& Error)
{
    FString Pin;
    if (GConfig && GConfig->GetString(TEXT("FactoryOutpost.Startup"),TEXT("RequiredProfile"),Pin,GGameIni))
    {
        Pin.TrimStartAndEndInline();
        if (!Pin.IsEmpty())
        {
            if (!EnsureResolver(Error)) return;
            Required=FName(*Pin.Left(NAME_SIZE-1));
            if (Pin.Len()>128 || !OutpostPolicy::SafeId(Required)) Reject(TEXT("Invalid required Outpost profile ID."),Error);
        }
    }
    auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    TArray<FAssetData> Assets;
    Registry.GetAssetsByClass(UOutpostProfileAsset::StaticClass()->GetClassPathName(),Assets,true);
    Assets.Sort([](const auto& A,const auto& B){return A.PackageName.LexicalLess(B.PackageName);});
    for (const auto& Entry:Assets)
        if (auto* Asset=Cast<UOutpostProfileAsset>(Entry.GetAsset()); Asset && Asset->RequestActivation)
        {
            FString Why;
            if (!Queue(Asset->Plugin,Asset,Asset->Mode,Why) && Error.IsEmpty()) Error=Why;
        }
}

// Merge additive orders before edits so registration order cannot change
// references, prerequisite resolution or the effective snapshot.
bool UOutpostProviderRegistry::Prepare(const FFactoryResolvedPlan& Plan,FString& Error)
{
    using namespace OutpostPolicy;
    bClosed=true;
    if (!Errors.IsEmpty()) { Error=Errors[0]; return false; }
    const auto* Store=GetWorld()->GetSubsystem<UOutpostWorldSubsystem>();
    if (!Store || bArmed || !Store->Candidates.IsEmpty())
        return Reject(TEXT("Use a single Outpost profile API for the selected policy."),Error);
    Requests.Sort([](const UOutpostProfileAsset& L,const UOutpostProfileAsset& R)
    { return L.ProfileId.LexicalLess(R.ProfileId); });
    const auto Choice=OutpostRules::Select(Requests,Requests.Num(),VanillaId,Required,FName());
    if (Choice.Reason!=OutpostRules::Fault::None)
    {
        const FString Candidate=Choice.Source<0?Required.ToString():Requests[Choice.Source]->ProfileId.ToString();
        const FString Against=Choice.Base<0?VanillaId.ToString():Requests[Choice.Base]->ProfileId.ToString();
        return Reject(DecisionError(Choice)+TEXT(" / ")+Candidate+TEXT(" / ")+Against,Error);
    }
    const auto* Base=Choice.Base>=0?Requests[Choice.Base].Get():nullptr;
    auto* D=NewObject<UOutpostProvider>(this,NAME_None,RF_Transient);
    D->Plugin=Base?Base->Plugin:OwnerId;
    D->Selection=Plan.Stamp.Campaign;
    D->Revision=Base?Base->ContentRevision:1;
    State.Id=Base?Base->ProfileId:VanillaId;
    State.ProviderId=Base?Base->ProviderId:OwnerId;
    State.Revision=D->Revision;
    State.Vanilla=!Base;
    if (Base)
    {
        D->Building=CopyDomain(D,Base->Building,TEXT("Hardware"));
        D->Progression=CopyDomain(D,Base->Progression,TEXT("Progress"));
        D->CombinedSite=Base->CombinedSite;
        D->HubControl=Base->HubControl;
        D->RiftControl=Base->RiftControl;
        D->Rebalance=Base->Rebalance;
        D->Track=Base->Track;
        D->Guide=Base->Guide;
    }
    const auto Domain=[&](bool IsHardware)
    {
        auto& P=IsHardware?D->Building:D->Progression;
        if (!P)
        {
            P=NewObject<UOutpostProfile>(D);
            P->Id=FName(*(State.Id.ToString()+(IsHardware?TEXT(".Hardware"):TEXT(".Orders"))));
        }
        return P.Get();
    };
    TSet<FName> ActiveIds;
    TMap<FName,FName> Owners;
    TSet<FString> Writes;
    FString Manifest=TEXT("Outpost|1.1|");
    for (const auto& Ref:Requests)
    {
        const auto* A=Ref.Get();
        if (A->Campaign!=Plan.Stamp.Campaign || !Plan.Providers.Contains(bClaim?A->Plugin:A->ProfileId))
            return Reject(TEXT("Missing or out-of-scope Outpost request ")+A->ProfileId.ToString(),Error);
        Manifest+=FString::Printf(TEXT("%s|%s|%d|%s|%d|%s|"),*A->ProviderId.ToString(),*A->ProfileId.ToString(),
            A->ContentRevision,*A->BaseProfileId.ToString(),A->BaseRevision,*A->Campaign.ToString());
        ActiveIds.Add(A->ProviderId);
        if (A!=Base) State.Extensions.Add(A->ProfileId);
        if (A->Progression)
        {
            for (const auto& O:A->Progression->Orders)
            {
                if (Owners.Contains(O.Id)) return Reject(TEXT("Duplicate order ")+O.Id.ToString(),Error);
                Owners.Add(O.Id,A->Plugin);
            }
            if (A!=Base)
            {
                auto* P=Domain(false);
                P->Orders.Append(A->Progression->Orders);
                for (FName Id:A->Progression->RequiredProviders) P->RequiredProviders.AddUnique(Id);
            }
        }
    }
    for (const auto& Ref:Requests)
    {
        const auto* A=Ref.Get();
        for (const auto& Edit:A->Settings)
        {
            if (Base && A!=Base && !Base->Grants.ContainsByPredicate([&](const FOutpostExtensionGrant& Grant)
                {return Grant.ProfileId==A->ProfileId && Grant.Fields.Contains(Edit.Field) && Grant.Targets.Contains(Edit.Target);}))
                return Reject(TEXT("Unapproved Outpost setting ")+A->ProfileId.ToString()+TEXT(" / ")+Edit.Target.ToString(),Error);
            FString Why;
            if (!Write(*Domain(Hardware(Edit.Field)),Edit,Writes,Why))
                return Reject(A->ProfileId.ToString()+TEXT(" / ")+Why,Error);
        }
    }
    FString Digest,Why;
    if (!ResolveDefinition(*D,Digest,Why,&Owners,&Writes) || !ValidateTrack(*D,Plan,Why,&ActiveIds))
        return Reject(Why,Error);
    Manifest+=Digest;
    const FTCHARToUTF8 Bytes(*Manifest.ToLower());
    State.Fingerprint=FMD5::HashBytes(reinterpret_cast<const uint8*>(Bytes.Get()),Bytes.Length());
    Pending=D;
    return true;
}

bool UOutpostProviderRegistry::Arm(UOutpostProvider* Definition,const FOutpostProfileState& Profile,FString& Error)
{
    if (!Definition || bArmed || Profile.Id.IsNone() || Profile.Fingerprint.IsEmpty())
        return Reject(TEXT("Outpost expected exactly one valid profile owner."),Error);
    State=Profile;
    Pending=Definition;
    bClosed=true;
    bArmed=true;
    // A plan can still roll back. Do not publish controls, change descriptors,
    // grant unlocks, start orders or fire the ready delegate here.
    return true;
}

bool UOutpostProviderRegistry::ArmLegacy(UOutpostProvider* D,const FString& Hash,FString& Error)
{
    if (!D || bResolver) return Reject(TEXT("Conflicting legacy and typed Outpost profiles."),Error);
    FOutpostProfileState Legacy;
    Legacy.Id=D->Building?D->Building->Id:D->Progression->Id;
    Legacy.ProviderId=D->Plugin;
    Legacy.Revision=D->Revision;
    Legacy.Fingerprint=Hash;
    return Arm(D,Legacy,Error);
}

bool UOutpostProviderRegistry::StageClaim(FName Plugin,UOutpostProfile* Building,const FFactoryResolvedPlan& Plan,FString& Error)
{
    if (!Building || bResolver || bArmed || !OutpostPolicy::Owns(Plugin,Building->Id))
        return Reject(TEXT("A combined-site claim conflicts with an existing profile or owner."),Error);
    // A v1 campaign already holds a reachable FactoryParts writer. Normalize
    // its callback into the same request as a new external combined profile.
    auto* A=NewObject<UOutpostProfileAsset>(this,NAME_None,RF_Transient);
    A->Plugin=Plugin;
    A->ProviderId=FName(*(Plugin.ToString()+TEXT(".Outpost")));
    A->ProfileId=Building->Id;
    A->Campaign=Plan.Stamp.Campaign;
    A->ContentRevision=Building->DefinitionVersion;
    A->CombinedSite=true;
    A->HubControl=EOutpostControl::Provider;
    A->RiftControl=EOutpostControl::Provider;
    A->Building=OutpostPolicy::CopyDomain(A,Building,TEXT("ClaimSnapshot"));
    for (const auto& Row:Plan.Definitions)
        if (Row.Shipment!=EFactoryShipmentAction::None && OutpostPolicy::Owns(Plugin,Row.Track))
        {
            if (!A->Track.IsNone() && A->Track!=Row.Track) { A->Track=NAME_None; break; }
            A->Track=Row.Track;
        }
    FString Why;
    if (!Validate(A,Why)) return Reject(Why,Error);
    bClaim=true;
    Requests.Add(A);
    return Prepare(Plan,Error) && Arm(Pending,State,Error);
}

bool UOutpostProviderRegistry::Bind(AOutpostWorldState& WorldState,const FOutpostProfileState& Saved,FString& Error)
{
    auto* World=GetWorld();
    auto* Store=World->GetSubsystem<UOutpostWorldSubsystem>();
    auto* Coordinator=World->GetSubsystem<UFactoryWorldPlan>();
    if (!Store || !Coordinator || !Coordinator->HasApplied() || !Coordinator->GetPlan() || !Errors.IsEmpty() ||
        (bResolver && !bArmed) || (!bArmed && (!Store->Candidates.IsEmpty() || !Store->RecipeProvider.IsNone())))
        return Reject(TEXT("Outpost policy could not be bound to the applied plan."),Error);
    if (!bArmed)
    {
        State.Id=OutpostPolicy::VanillaId;
        State.ProviderId=OutpostPolicy::OwnerId;
        State.Revision=1;
        State.Vanilla=true;
        State.Fingerprint=TEXT("factoryoutpost.vanilla.1");
    }
    if (!Saved.Id.IsNone() && !Saved.Matches(State))
        return Reject(TEXT("Outpost profile, extension or fingerprint mismatch. Restore the original provider set."),Error);
    if (bBound) return true;
    // Check saved and currently installed content before publishing even a
    // provisional registry view. This call performs no charges or grants.
    if (WorldState.GetWorld()!=World) return Reject(TEXT("Wrong Outpost binding world."),Error);
    if (WorldState.HasAuthority() && !WorldState.ActivateProvider(Error)) return false;
    if (Pending)
    {
        if (Pending->CombinedSite) Store->RecipeProvider=Pending->Plugin;
        if (!Pending->Track.IsNone())
            for (const auto* Row:Coordinator->GetPlan()->Track(Pending->Track))
            {
                auto& View=Guide.Add_GetRef(*Row);
                if (View.Shipment==EFactoryShipmentAction::Order && Pending->Progression)
                    if (const auto* O=Pending->Progression->Orders.FindByPredicate([&](const auto& Entry){return Entry.Id==View.Order;}))
                        if (O->Movements.Num()==1) View.Movement=FName(*FString::Printf(TEXT("FactoryOutpost.Rift.Motion.%d"),O->Movements[0]));
            }
        Store->ActiveProvider=Pending;
    }
    Store->ActiveHash=State.Fingerprint;
    bBound=true;
    bClosed=true;
    return true;
}

void UOutpostProviderRegistry::Publish()
{
    if (!bBound || bReady) return;
    bReady=true;
    OnProfileReady.Broadcast(State);
}

TArray<FOutpostOrder> UOutpostProviderRegistry::GetOrders() const
{
    const auto* WorldState=bReady?AOutpostWorldState::Get(this):nullptr;
    return WorldState?WorldState->GetProgressionSelection().Orders:TArray<FOutpostOrder>{};
}

TArray<FFactoryDefinition> UOutpostProviderRegistry::GetGuide() const
{
    return bReady?Guide:TArray<FFactoryDefinition>{};
}

void UOutpostProviderRegistry::Undo()
{
    if (auto* World=GetWorld())
        if (auto* Store=World->GetSubsystem<UOutpostWorldSubsystem>())
        {
            if (Pending && Pending->CombinedSite && Store->RecipeProvider==Pending->Plugin)
            {
                Store->RecipeProvider=NAME_None;
                Store->CampaignBuildingProfile=nullptr;
            }
            Store->ActiveProvider=nullptr;
            Store->ActiveHash.Reset();
        }
    bClaim=bBound=bReady=bArmed=false;
    Pending=nullptr;
    State={};
    Guide.Reset();
}

void UOutpostProviderRegistry::Deinitialize()
{
    Undo();
    Sources.Reset();
    Requests.Reset();
    Errors.Reset();
    OnProfileReady.Clear();
    Super::Deinitialize();
}
