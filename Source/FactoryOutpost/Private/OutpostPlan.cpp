#include "OutpostPlan.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/SecureHash.h"
#include "UObject/PropertyTag.h"

namespace OutpostStartup
{
static IOutpostPlanBridge* Adapter = nullptr;
static int32 WorldCount = 0;

// Schema 2 is an existing on-disk identity. Keep its ordering and encoding,
// including the original physical layout signature, independent of collision.
static FString Names(const TArray<FName>& Values)
{
    TArray<FString> Sorted;
    for (FName Value : Values) Sorted.Add(Value.ToString().ToLower());
    Sorted.Sort();
    FString Result;
    for (const FString& Value : Sorted) Result.Appendf(TEXT("%d:%s"),Value.Len(),*Value);
    return Result;
}

static void AppendRow(FString& Key,const FOutpostDefinition& R)
{
    Key.Appendf(TEXT("%s|%s|%s|%d|%d|%d|%d|%s|%s|%s|%d|%d|%d|%s|%s|%s|%s|"),
        *Names({R.Id}),*Names({R.Handler}),*Names({R.Layout}),R.HandlerVersion,R.StructuralRevision,
        int32(R.bEntry),int32(R.bRequired),*Names({R.Track}),*Names(R.Before),*Names(R.After),
        int32(R.bEndsTrack),int32(R.Shipment),R.NativePhase,*Names({R.Order}),*Names({R.Movement}),
        *Names({R.Target}),*Names({R.Field}));
    if (!R.Schematic.IsNull() || !R.TrialPhaseClass.IsNull() || !R.ShipmentCost.IsEmpty())
    {
        Key.Appendf(TEXT("gate=%s|trial=%s|anchor=%d|offset=%.9g|"),*R.Schematic.ToString().ToLower(),
            *R.TrialPhaseClass.ToString().ToLower(),R.TrialAfterNative,R.TrialPriorityOffset);
        TArray<FString> Costs;
        for (const auto& Item:R.ShipmentCost)
            Costs.Add(FString::Printf(TEXT("%s=%d"),*Item.Item.ToString().ToLower(),Item.Amount));
        Costs.Sort();
        Key+=FString::Join(Costs,TEXT(","))+TEXT("|");
    }
    Key+=Names(R.Requires)+TEXT("|")+Names(R.RequiredPorts)+TEXT("|")+Names(R.PhysicalPorts)+TEXT("|");
    if (R.Bounds.IsValid)
        Key.Appendf(TEXT("%.17g,%.17g,%.17g,%.17g,%.17g,%.17g|"),R.Bounds.Min.X,R.Bounds.Min.Y,
            R.Bounds.Min.Z,R.Bounds.Max.X,R.Bounds.Max.Y,R.Bounds.Max.Z);
    TArray<FString> Routes;
    for (const auto& Route:R.Routes) Routes.Add(Names(Route.Requires));
    Routes.Sort();
    Key+=FString::Join(Routes,TEXT("|"))+TEXT("\n");
}
}

bool FOutpostActorBinding::Matches(const AActor* Actor,const UWorld* World) const
{
    return World && IsBound() && IsValid(Actor) && Actor->GetWorld()==World &&
        ActorClass==FSoftClassPath(Actor->GetClass()) && ActorPath==FSoftObjectPath(Actor);
}

bool FOutpostActorBinding::Bind(const AActor* Actor,UWorld* World)
{
    if (IsBound()) return Matches(Actor,World);
    if (!World || !IsValid(Actor) || Actor->GetWorld()!=World || Actor->IsActorBeingDestroyed()) return false;
    ActorClass=FSoftClassPath(Actor->GetClass());
    ActorPath=FSoftObjectPath(Actor);
    Id=FGuid::NewGuid();
    return true;
}

AActor* FOutpostActorBinding::Resolve(UWorld* World,AActor* SavedReference) const
{
    if (!IsBound() || !World) return nullptr;
    AActor* Candidate=IsValid(SavedReference)?SavedReference:Cast<AActor>(ActorPath.ResolveObject());
    return Matches(Candidate,World)?Candidate:nullptr;
}

// A local reader for the previous tagged save structs. Never redirect another
// mod's script package globally, especially when it is installed alongside us.
bool FOutpostActorBinding::SerializeFromMismatchedTag(const FPropertyTag& Tag,FStructuredArchive::FSlot Slot)
{
    if (!Tag.GetType().IsStruct(TEXT("FactoryActorBinding"))) return false;
    StaticStruct()->SerializeItem(Slot,this,nullptr);
    return true;
}

bool FOutpostPlanStamp::SerializeFromMismatchedTag(const FPropertyTag& Tag,FStructuredArchive::FSlot Slot)
{
    if (!Tag.GetType().IsStruct(TEXT("FactoryPlanStamp"))) return false;
    StaticStruct()->SerializeItem(Slot,this,nullptr);
    return true;
}

bool FOutpostPlanStamp::Matches(const FOutpostPlanStamp& Other) const
{
    return IsBound() && Schema==Other.Schema && Campaign==Other.Campaign && Structure==Other.Structure;
}

const FOutpostDefinition* FOutpostResolvedPlan::Find(FName Id) const
{
    return Definitions.FindByPredicate([Id](const auto& Row){return Row.Id==Id;});
}

TArray<const FOutpostDefinition*> FOutpostResolvedPlan::Track(FName Id) const
{
    TArray<const FOutpostDefinition*> Rows;
    if (!Id.IsNone()) for (const auto& Row:Definitions)
        if (Row.Track==Id && Reachable.Contains(Row.Id)) Rows.Add(&Row);
    return Rows;
}

IOutpostPlanBridge* UOutpostPlan::Bridge() { return OutpostStartup::Adapter; }

bool UOutpostPlan::Install(IOutpostPlanBridge& Adapter)
{
    if (Bridge()==&Adapter) return true;
    if (!IsInGameThread() || Bridge() || OutpostStartup::WorldCount)
    {
        UE_LOG(LogTemp,Error,TEXT("Outpost bridge rejected. Install one adapter at module startup before world creation."));
        return false;
    }
    OutpostStartup::Adapter=&Adapter;
    return true;
}

void UOutpostPlan::Remove(IOutpostPlanBridge& Adapter)
{
    if (Bridge()==&Adapter && ensure(IsInGameThread() && !OutpostStartup::WorldCount))
        OutpostStartup::Adapter=nullptr;
}

void UOutpostPlan::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    ++OutpostStartup::WorldCount;
}

void UOutpostPlan::Deinitialize()
{
    --OutpostStartup::WorldCount;
    Handlers.Reset();
    Offers.Reset();
    Super::Deinitialize();
}

const TCHAR* UOutpostPlan::StartupSection()
{
    return Bridge()?TEXT("FactoryParts.Startup"):TEXT("FactoryOutpost.Startup");
}

FName UOutpostPlan::StartupSelection()
{
    if (Bridge()) return Bridge()->Selection();
    if (FParse::Param(FCommandLine::Get(),TEXT("FactoryOutpostVanilla"))) return NAME_None;
    FString Selection;
    if (!FParse::Value(FCommandLine::Get(),TEXT("FactoryCampaign="),Selection) && GConfig)
        GConfig->GetString(StartupSection(),TEXT("Campaign"),Selection,GGameIni);
    Selection.TrimStartAndEndInline();
    return Selection.IsEmpty() || Selection.Equals(TEXT("Vanilla"),ESearchCase::IgnoreCase)
        ? NAME_None : FName(*Selection.Left(NAME_SIZE-1));
}

FOutpostPlanOffer UOutpostPlan::NativeProvider(FName Plugin,FName Capability)
{
    FOutpostPlanOffer Offer;
    Offer.Pack.Id=Offer.Pack.Plugin=Plugin;
    Offer.Pack.AssetRoot=TEXT("/")+Plugin.ToString();
    Offer.Pack.Contract.Id=TEXT("FactoryOutpost.Plan");
    Offer.Capabilities.Add(Capability,ContractVersion);
    return Offer;
}

bool UOutpostPlan::RegisterProvider(const FOutpostPlanOffer& Offer,FString& Error)
{
    if (bClosed) { Error=TEXT("Outpost registration has closed."); return false; }
    if (Bridge()) return Bridge()->Offer(GetWorld(),Offer,Error);
    const auto& P=Offer.Pack;
    if (const auto* Prior=Offers.Find(P.Id))
    {
        if (FOutpostPlanOffer::StaticStruct()->CompareScriptStruct(Prior,&Offer,0)) return true;
        Failure=Error=TEXT("Conflicting Outpost offer ")+P.Id.ToString();
        return false;
    }
    if (P.Id.IsNone() || P.Plugin.IsNone() || P.ContentRevision<1 || P.SchemaVersion!=1 ||
        P.AssetRoot!=TEXT("/")+P.Plugin.ToString() || P.Contract.Id!=TEXT("FactoryOutpost.Plan") ||
        (!Offer.Campaign.IsNone() && !Offer.ExtendsCampaign.IsNone()) ||
        (P.Id!=P.Plugin && !P.Id.ToString().StartsWith(P.Plugin.ToString()+TEXT("."))))
    { Failure=Error=TEXT("Invalid Outpost offer ")+P.Id.ToString(); return false; }
    Offers.Add(P.Id,Offer);
    return true;
}

bool UOutpostPlan::RegisterHandler(FOutpostHandler Handler,FString& Error)
{
    if (bClosed) { Error=TEXT("Outpost registration has closed."); return false; }
    if (Bridge()) return Bridge()->Handler(GetWorld(),MoveTemp(Handler),Error);
    const FName Id=Handler.Id;
    if (!Id.ToString().StartsWith(Handler.Owner.ToString()+TEXT(".")) || Handlers.Contains(Id) ||
        Handler.Version!=1 || !Handler.Apply || !Handler.Undo)
    { Failure=Error=TEXT("Invalid Outpost handler ")+Id.ToString(); return false; }
    Handlers.Add(Id,MoveTemp(Handler));
    return true;
}

bool UOutpostPlan::KnowsCampaign(FName Id) const
{
    if (Bridge()) return Bridge()->Knows(GetWorld(),Id);
    if (Id.IsNone()) return true;
    int32 Count=0;
    for (const auto& Pair:Offers) if (Pair.Value.Campaign==Id) ++Count;
    return Count==1;
}

const FOutpostResolvedPlan* UOutpostPlan::GetPlan() const
{
    if (!Failure.IsEmpty()) return nullptr;
    if (Bridge() && !Bridge()->Read(GetWorld(),View.Stamp.IsBound()?nullptr:&View)) return nullptr;
    return View.Stamp.IsBound()?&View:nullptr;
}

bool UOutpostPlan::HasApplied() const
{
    return Failure.IsEmpty() && (Bridge()?Bridge()->Applied(GetWorld()):bReady);
}

void UOutpostPlan::RejectAppliedWorld(const FString& Reason)
{
    Failure=Reason.IsEmpty()?TEXT("Outpost activation failed."):Reason;
    if (Bridge()) { Bridge()->Reject(GetWorld(),Failure); return; }
    bReady=false;
    while (!Applied.IsEmpty())
    {
        const auto& Row=View.Definitions[Applied.Pop()];
        Handlers.FindChecked(Row.Handler).Undo(Row);
    }
}

void UOutpostPlan::PublishCommitted(const FOutpostCommittedEvent& Event)
{
    if (Bridge() && HasApplied() && GetWorld()->GetNetMode()!=NM_Client)
        Bridge()->Committed(GetWorld(),Event);
}

bool UOutpostPlan::Finish(FString& Error)
{
    if (bClosed) { Error=Failure; return HasApplied(); }
    bClosed=true;
    if (Bridge())
    {
        UE_LOG(LogTemp,Display,TEXT("Factory Outpost using external plan bridge."));
        return Bridge()->Finish(GetWorld(),Error);
    }
    if (!Failure.IsEmpty()) { Error=Failure; return false; }
    UE_LOG(LogTemp,Display,TEXT("Factory Outpost using standalone resolver (no shared coordinator)."));
    if (!ResolveLocal(Error)) { Failure=Error; return false; }
    for (const auto& Row:View.Definitions)
        if (const auto* H=Handlers.Find(Row.Handler); H && H->Prepare && !H->Prepare(Row,Error))
        { RejectAppliedWorld(Error); return false; }
    for (int32 I=0; I<View.Definitions.Num(); ++I)
    {
        const auto& Row=View.Definitions[I];
        if (const auto* H=Handlers.Find(Row.Handler))
        {
            Applied.Add(I);
            if (!H->Apply(Row,Error)) { RejectAppliedWorld(Error); return false; }
        }
    }
    bReady=true;
    return true;
}

// Only Outpost.Sites and Outpost-owned registration callbacks exist here.
// A bridged world never enters this function. No recipes, payments or grants
// are committed during resolution.
bool UOutpostPlan::ResolveLocal(FString& Error)
{
    using namespace OutpostStartup;
    const auto Fail=[&](FString Message){ Error=MoveTemp(Message); return false; };
    const FName Native(TEXT("FactoryOutpost")), Sites(TEXT("FactoryOutpost.Sites"));
    const FName Selection=StartupSelection();
    if (!KnowsCampaign(Selection))
        return Fail(TEXT("Expected one installed owner for ")+Selection.ToString());
    const auto* Base=Offers.Find(Native);
    if (!Base || Base->Capabilities.FindRef(Sites)!=1)
        return Fail(TEXT("Missing native Outpost layout."));
    View.Stamp.Campaign=Selection;
    for (const auto& Pair:Offers)
    {
        const auto& Offer=Pair.Value;
        if (Pair.Key==Native || (!Offer.Campaign.IsNone() && Offer.Campaign!=Selection) ||
            (!Offer.ExtendsCampaign.IsNone() && Offer.ExtendsCampaign!=Selection)) continue;
        if (!Offer.Capabilities.IsEmpty()) return Fail(TEXT("External capabilities require a shared plan."));
        for (const auto& Need:Offer.Pack.Requirements)
            if (Need.Id!=Sites || Need.MinVersion!=1 || Need.MaxVersion<1)
                return Fail(TEXT("Missing compatible capability ")+Need.Id.ToString());
        View.Providers.Add(Pair.Key);
    }
    View.Providers.Sort(FNameLexicalLess());
    View.Providers.Insert(Native,0);
    FString Key=Selection.ToString().ToLower()+TEXT("\n");
    TMap<FName,FOutpostDefinition> Rows;
    for (FName Owner:View.Providers)
    {
        Key+=Names({Owner})+TEXT("\n");
        if (Owner==Native) Key+=Names({Sites})+TEXT("=1\n");
        for (const auto& R:Offers.FindChecked(Owner).Definitions)
        {
            if (Rows.Contains(R.Id) || !R.Id.ToString().StartsWith(Owner.ToString()+TEXT(".")) ||
                R.StructuralRevision<1 || !R.Field.IsNone() || !R.Target.IsNone() ||
                (!R.PhysicalPorts.IsEmpty() && Owner!=Native))
                return Fail(TEXT("Invalid or duplicate Outpost definition ")+R.Id.ToString());
            if (!R.Handler.IsNone())
            {
                const auto* H=Handlers.Find(R.Handler);
                if (!H || H->Version!=R.HandlerVersion || (H->Owner!=Owner &&
                    !(Owner==TEXT("FactoryOutpost.Profiles") && H->Owner==Native)))
                {
                    if (!R.bRequired) continue;
                    return Fail(TEXT("Unavailable Outpost handler ")+R.Handler.ToString());
                }
            }
            Rows.Add(R.Id,R);
        }
    }
    TArray<FName> Order;
    Rows.GetKeys(Order);
    Order.Sort(FNameLexicalLess());
    const auto Ready=[](const TArray<FName>& Needs,const TSet<FName>& Done)
    { return !Needs.ContainsByPredicate([&](FName Need){return !Done.Contains(Need);}); };
    const auto RouteReady=[&](const FOutpostDefinition& R,const TSet<FName>& Done)
    {
        if (!Ready(R.Requires,Done) || (!R.Layout.IsNone() && !Done.Contains(R.Layout))) return false;
        if (R.Routes.IsEmpty()) return R.bEntry || !R.Requires.IsEmpty();
        return R.Routes.ContainsByPredicate([&](const auto& Route){return Ready(Route.Requires,Done);});
    };
    for (int32 Last=-1; Last!=View.Reachable.Num();)
    {
        Last=View.Reachable.Num();
        for (FName Id:Order)
            if (!View.Reachable.Contains(Id) && RouteReady(Rows.FindChecked(Id),View.Reachable))
                View.Reachable.Add(Id);
    }
    TMap<FName,TArray<FName>> Earlier;
    TMap<FName,FName> Ends;
    for (FName Id:Order)
    {
        const auto& R=Rows.FindChecked(Id);
        const auto* Layout=Rows.Find(R.Layout);
        if ((!R.Layout.IsNone() && !Layout) || R.RequiredPorts.ContainsByPredicate(
            [&](FName Port){return !Layout || !Layout->PhysicalPorts.Contains(Port);}))
            return Fail(TEXT("Missing layout or port for ")+Id.ToString());
        if (!View.Reachable.Contains(Id))
        {
            if (R.bRequired) return Fail(TEXT("Unreachable Outpost row ")+Id.ToString());
            continue;
        }
        const bool Shipment=R.Shipment!=EOutpostShipmentAction::None;
        const bool HasOrder=R.Shipment==EOutpostShipmentAction::TrialPhase || R.Shipment==EOutpostShipmentAction::Order;
        if ((R.Track.IsNone() && (Shipment || R.bEndsTrack || R.Before.Num() || R.After.Num())) ||
            (Shipment && R.Movement.IsNone()) || HasOrder!=(!R.Order.IsNone()) ||
            (R.Shipment==EOutpostShipmentAction::NativePhase)!=(R.NativePhase>0) ||
            (R.bEndsTrack && Ends.Contains(R.Track)))
            return Fail(TEXT("Invalid Outpost track row ")+Id.ToString());
        if (R.bEndsTrack) Ends.Add(R.Track,Id);
        for (const auto* List:{&R.Before,&R.After}) for (FName Anchor:*List)
        {
            if (!View.Reachable.Contains(Anchor) || Rows.FindChecked(Anchor).Track!=R.Track)
                return Fail(TEXT("Missing guide anchor ")+Anchor.ToString());
            if (List==&R.Before) Earlier.FindOrAdd(Anchor).Add(Id);
            else Earlier.FindOrAdd(Id).Add(Anchor);
        }
        AppendRow(Key,R);
    }
    TSet<FName> Done;
    while (Done.Num()<View.Reachable.Num())
    {
        const auto* Next=Order.FindByPredicate([&](FName Id)
        {
            if (Done.Contains(Id) || !View.Reachable.Contains(Id)) return false;
            const auto& R=Rows.FindChecked(Id);
            if (const auto* Needs=Earlier.Find(Id); Needs && !Ready(*Needs,Done)) return false;
            if (Ends.FindRef(R.Track)==Id && Order.ContainsByPredicate([&](FName Other)
                { return Id!=Other && !Done.Contains(Other) && View.Reachable.Contains(Other) &&
                    Rows.FindChecked(Other).Track==R.Track; })) return false;
            return RouteReady(R,Done);
        });
        if (!Next) return Fail(TEXT("Outpost guide ordering cycle."));
        Done.Add(*Next);
        View.Definitions.Add(Rows.FindChecked(*Next));
    }
    FTCHARToUTF8 Bytes(*Key);
    FSHAHash Digest;
    FSHA1::HashBuffer(Bytes.Get(),Bytes.Length(),Digest.Hash);
    View.Stamp.Structure=Digest.ToString();
    return true;
}
