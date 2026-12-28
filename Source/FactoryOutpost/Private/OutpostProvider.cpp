#include "OutpostProvider.h"
#include "OutpostPolicy.h"
#include "OutpostProviderRegistry.h"
#include "OutpostWorldSubsystem.h"
#include "OutpostSettingsRemoteCall.h"
#include "FGPlayerController.h"
#include "OutpostWorldState.h"
#include "OutpostCampaignSite.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "Interfaces/IPluginManager.h"
#include "Module/ModModule.h"
#include "FGRecipe.h"
#include "Resources/FGItemDescriptor.h"
#include "FGGamePhase.h"
#include "FGSchematic.h"
#include "Misc/SecureHash.h"
#include "Misc/PackageName.h"

namespace OutpostPolicy
{
bool Owns(FName Plugin,FName Id)
{
    return !Plugin.IsNone() && !Id.IsNone() &&
        Id.ToString().StartsWith(Plugin.ToString()+TEXT("."),ESearchCase::IgnoreCase);
}
bool InPlugin(const UObject& Asset,FName Plugin)
{
    const FString Package=Asset.GetOutermost()->GetName();
    if (Package.StartsWith(TEXT("/")+Plugin.ToString()+TEXT("/"))) return true;
    if (Package.StartsWith(TEXT("/Script/")))
        if (const auto Owner=IPluginManager::Get().FindEnabledPlugin(Plugin.ToString()))
            for (const auto& Module:Owner->GetDescriptor().Modules)
                if (Package==TEXT("/Script/")+Module.Name.ToString()) return true;
    return false;
}
FName AssetOwner(const UObject& Asset)
{
    FString Root,Rest;
    Asset.GetOutermost()->GetName().RightChop(1).Split(TEXT("/"),&Root,&Rest);
    return FName(*Root);
}

bool EditField(UOutpostProfile& P,const FOutpostChange& Edit)
{
    const auto Id=Edit.Target;
    const int32 Value=Edit.Value;
    if (Edit.Field==EOutpostField::LinkedStorageRange)
    {
        if (Id!=TEXT("FactoryOutpost.LinkedStorage") || Value<1 || Value>1000000) return false;
        P.LinkedStorageRange=float(Value);
        return true;
    }
    if (Edit.Field==EOutpostField::NativeAmount || Edit.Field==EOutpostField::ConstructionAmount)
    {
        auto* Item=Edit.Item.LoadSynchronous();
        if (!Item || Value<=0) return false;
        const auto Update=[&](auto& Bill)
        {
            for (auto& Cost:Bill.Cost) if (Cost.ItemClass.Get()==Item) { Cost.Amount=Value; return true; }
            return false;
        };
        if (Edit.Field==EOutpostField::NativeAmount)
        {
            for (auto& Bill:P.NativeBills)
                if (Bill.Phase.ToString().Equals(Id.ToString(),ESearchCase::IgnoreCase)) return Update(Bill);
        }
        else
        {
            for (auto& Bill:P.ConstructionBills)
                if (Id==(Bill.Hub?TEXT("FactoryOutpost.Hub"):TEXT("FactoryOutpost.Rift"))) return Update(Bill);
            if (Id!=TEXT("FactoryOutpost.Hub") && Id!=TEXT("FactoryOutpost.Rift")) return false;
            FOutpostConstructionBill NewBill;
            if (!SeedConstructionBill(Id==TEXT("FactoryOutpost.Hub"),NewBill) || !Update(NewBill)) return false;
            P.ConstructionBills.Add(MoveTemp(NewBill));
            return true;
        }
        // Copy an unmodified stock bill before changing one existing item.
        const FString Path=Id.ToString();
        if (!Path.StartsWith(TEXT("/Game/FactoryGame/GamePhases/GP_Project_Assembly_Phase_")) ||
            !FPackageName::IsValidObjectPath(Path)) return false;
        FOutpostPhaseBill NewBill;
        NewBill.Phase=TSoftObjectPtr<UFGGamePhase>(FSoftObjectPath(Path));
        const auto* Phase=NewBill.Phase.LoadSynchronous();
        if (!Phase) return false;
        NewBill.Cost=Phase->mCosts;
        if (!Update(NewBill)) return false;
        P.NativeBills.Add(MoveTemp(NewBill));
        return true;
    }
    if (Edit.Field==EOutpostField::Tier)
    {
        if (Value<0 || Value>9) return false;
        for (auto& T:P.Tiers) if (T.Schematic.ToString().Equals(Id.ToString(),ESearchCase::IgnoreCase))
        { T.Tier=Value; return true; }
        const FString Path=Id.ToString();
        if (!FPackageName::IsValidObjectPath(Path)) return false;
        FOutpostTierAssignment NewTier;
        NewTier.Schematic=TSoftClassPtr<UFGSchematic>(FSoftObjectPath(Path));
        auto* Milestone=NewTier.Schematic.LoadSynchronous();
        if (!Milestone || UFGSchematic::GetType(Milestone)!=ESchematicType::EST_Milestone) return false;
        NewTier.Tier=Value;
        P.Tiers.Add(MoveTemp(NewTier));
        return true;
    }
    if (Edit.Field==EOutpostField::Movement || Edit.Field==EOutpostField::OrderAmount)
        for (auto& O:P.Orders) if (O.Id==Id)
        {
            if (Edit.Field==EOutpostField::Movement)
            {
                if (Value<1 || Value>8 || O.Movements.Num()!=1) return false;
                O.Movements[0]=Value;
                return true;
            }
            if (Value<=0 || Edit.Item.IsNull()) return false;
            for (auto& Cost:O.Cost) if (Cost.ItemClass.Get()==Edit.Item.LoadSynchronous())
            { Cost.Amount=Value; return true; }
        }
    if (Value!=0 && Value!=1) return false;
    const auto Rule=Value?EOutpostOverride::Enabled:EOutpostOverride::Disabled;
    if (Edit.Field==EOutpostField::Input)
    {
        for (auto& I:P.Inputs) if (I.InputId==Id) { I.Override=Rule; return true; }
        auto& I=P.Inputs.AddDefaulted_GetRef(); I.InputId=Id; I.Override=Rule; return true;
    }
    if (Edit.Field==EOutpostField::Pad)
    {
        for (auto& Pad:P.Pads) if (Pad.PadId==Id) { Pad.Enabled=Value!=0; return true; }
        auto& Pad=P.Pads.AddDefaulted_GetRef(); Pad.PadId=Id; Pad.Enabled=Value!=0; return true;
    }
    if (Edit.Field==EOutpostField::Feature)
    {
        const auto Key=StaticEnum<EOutpostFeature>()->GetValueByNameString(Id.ToString());
        if (Key<0 || Key>int64(EOutpostFeature::SharedDockMarker)) return false;
        for (auto& F:P.Features) if (int64(F.Feature)==Key) { F.Override=Rule; return true; }
        auto& F=P.Features.AddDefaulted_GetRef(); F.Feature=EOutpostFeature(Key); F.Override=Rule; return true;
    }
    return false;
}

bool Hardware(EOutpostField Field)
{
    return Field==EOutpostField::Input || Field==EOutpostField::Pad || Field==EOutpostField::Feature ||
        Field==EOutpostField::LinkedStorageRange || Field==EOutpostField::ConstructionAmount;
}

bool Write(UOutpostProfile& Profile,const FOutpostChange& Edit,TSet<FString>& Writes,FString& Error)
{
    const bool Amount=Edit.Field==EOutpostField::OrderAmount || Edit.Field==EOutpostField::NativeAmount ||
        Edit.Field==EOutpostField::ConstructionAmount;
    auto* Item=Amount?Edit.Item.LoadSynchronous():nullptr;
    const FString Key=FString::Printf(TEXT("%s|%d|%s|%s"),*Profile.Id.ToString(),int32(Edit.Field),
        *Edit.Target.ToString(),Item?*Item->GetPathName():TEXT("")).ToLower();
    if (Edit.Target.IsNone() || Edit.Target.ToString().Contains(TEXT("|")) ||
        (Edit.Field==EOutpostField::Feature && Edit.Target.ToString().Contains(TEXT(":"))) ||
        (Amount?!Item:!Edit.Item.IsNull()) || Writes.Contains(Key) || !EditField(Profile,Edit))
    { Error=TEXT("Invalid or competing Outpost write ")+Key; return false; }
    Writes.Add(Key);
    return true;
}

bool ValidateDelivery(const UOutpostProvider* Policy,const UOutpostProfile& Progression,
    bool Manual,const TArray<FName>& Completed,FString& Error)
{
    if (Policy && Policy->RiftControl!=EOutpostControl::Native && !Progression.NativeBills.IsEmpty())
    { Error=TEXT("Only native elevator controls accept native shipping bills."); return false; }
    for (const auto& Order:Progression.Orders)
    {
        if (Completed.Contains(Order.Id)) continue;
        if (!Manual)
        { Error=TEXT("Enable manual delivery for order ")+Order.Id.ToString(); return false; }
        if (Policy && (Order.DeliverAtHub?Policy->HubControl:Policy->RiftControl)==EOutpostControl::Disabled)
        { Error=TEXT("Order targets a disabled terminal ")+Order.Id.ToString(); return false; }
    }
    return true;
}

bool ResolveDefinition(UOutpostProvider& D,FString& Hash,FString& Error,
    const TMap<FName,FName>* OrderOwners,TSet<FString>* Recorded)
{
    const auto Reject=[&](FString Why){ Error=MoveTemp(Why); return false; };
    if (D.MinApi!=1 || D.MaxApi<1 || D.Revision<1 || (!D.Building && !D.Progression))
        return Reject(TEXT("Missing Outpost profile or incompatible API range."));
    if (D.Building && D.Progression && D.Building->Id==D.Progression->Id)
        return Reject(TEXT("Use distinct building and progression profile IDs."));
    if (!StaticEnum<EOutpostControl>()->IsValidEnumValue(int64(D.HubControl)) ||
        !StaticEnum<EOutpostControl>()->IsValidEnumValue(int64(D.RiftControl)))
        return Reject(TEXT("Unknown terminal control policy."));
    if (D.CombinedSite && (!D.Building || D.RiftControl==EOutpostControl::Native || D.HubControl==EOutpostControl::Native))
        return Reject(TEXT("Combined sites require explicit terminal owners and hardware."));
    if (D.Building && (!D.Building->Orders.IsEmpty() || !D.Building->Tiers.IsEmpty() || !D.Building->NativeBills.IsEmpty()))
        return Reject(TEXT("Place progression fields in the progression profile."));
    if (D.Progression && (!D.Progression->Features.IsEmpty() || !D.Progression->Pads.IsEmpty() ||
        !D.Progression->Inputs.IsEmpty() || !D.Progression->ConstructionBills.IsEmpty()))
        return Reject(TEXT("Place hardware fields in the building profile."));
    for (auto* P:{D.Building.Get(),D.Progression.Get()})
        if (P && !Owns(D.Plugin,P->Id)) return Reject(TEXT("Profile ID outside owner namespace."));
    if (D.RiftControl!=EOutpostControl::Native && !D.Building)
        return Reject(TEXT("Replacing elevator controls requires an explicit building profile."));
    if (!D.OfferSelection && !D.Guide.IsEmpty())
        return Reject(TEXT("An extension must reference the main provider's track."));
    for (const auto& R:D.Guide)
        if (!Owns(D.Plugin,R.Id) || R.Track!=D.Track || !R.Handler.IsNone() || !R.Target.IsNone() ||
            !R.Field.IsNone() || !R.Layout.IsNone() || !R.PhysicalPorts.IsEmpty())
            return Reject(TEXT("Guide rows must be owned track data without handlers, layouts or target writes."));
    FString Payload=FString::Printf(TEXT("%s|%s|%d|%d|%d|%d"),*D.Plugin.ToString(),*D.Selection.ToString(),
        D.Revision,int32(D.CombinedSite),int32(D.HubControl),int32(D.RiftControl));
    Payload+=TEXT("|")+D.Track.ToString();
    if (!D.Guide.IsEmpty() && D.Track.IsNone()) return Reject(TEXT("Guide rows require a track ID."));
    TSet<FString> LocalWrites;
    auto& Writes=Recorded?*Recorded:LocalWrites;
    TSet<FName> PatchIds;
    D.Rebalance.Sort([](const auto& A,const auto& B){ return A.Patch.ToString()<B.Patch.ToString(); });
    for (const auto& Grant:D.Rebalance)
    {
        const auto* Patch=Grant.Patch.LoadSynchronous();
        if (!Patch || Patch->Revision<1 || !Owns(AssetOwner(*Patch),Patch->Id) ||
            PatchIds.Contains(Patch->Id) || Patch->Changes.IsEmpty()) return Reject(TEXT("Invalid or duplicate Outpost patch."));
        PatchIds.Add(Patch->Id);
        auto* P=D.Building && D.Building->Id==Patch->Profile?D.Building.Get():D.Progression.Get();
        if (!P || P->Id!=Patch->Profile) return Reject(TEXT("Patch targets an unknown profile."));
        Payload+=FString::Printf(TEXT("|%s:%d"),*Patch->Id.ToString(),Patch->Revision);
        for (const auto& Edit:Patch->Changes)
        {
            if (Hardware(Edit.Field)!=(P==D.Building.Get()) || !Grant.Fields.Contains(Edit.Field)
                || !Grant.Targets.Contains(Edit.Target))
                return Reject(TEXT("Unauthorized Outpost write ")+Edit.Target.ToString());
            if (!Write(*P,Edit,Writes,Error)) return false;
        }
    }
    if (D.CombinedSite && ((!D.Building || !D.Building->ConstructionBills.IsEmpty()) ||
        (D.Progression && !D.Progression->NativeBills.IsEmpty())))
        return Reject(TEXT("Combined owners supply construction and phase costs through their selected recipe and guide."));
    if (D.Progression && !ValidateDelivery(&D,*D.Progression,
        !D.Building || D.Building->IsFeatureEnabled(EOutpostFeature::ManualDelivery),{},Error)) return false;
    if (D.RiftControl!=EOutpostControl::Native && D.Building->IsFeatureEnabled(EOutpostFeature::ConveyorInputs))
        return Reject(TEXT("Turn off native conveyor inputs when replacing elevator controls."));
    for (auto* P:{D.Building.Get(),D.Progression.Get()})
    {
        if (!P) continue;
        TArray<FString> Errors;
        if (!P->ValidatePolicy(Errors,P!=D.Building.Get() || D.RiftControl==EOutpostControl::Native))
            return Reject(FString::Join(Errors,TEXT(" ")));
        for (const auto& Order:P->Orders)
        {
            const FName Owner=OrderOwners && OrderOwners->Contains(Order.Id)?OrderOwners->FindRef(Order.Id):D.Plugin;
            if (!Owns(Owner,Order.Id) || Order.Id.ToString().Len()>128 || Order.Cost.IsEmpty())
                return Reject(TEXT("Order needs an owner-qualified ID and cost."));
            TSet<UClass*> Unlocks;
            for (const auto& U:Order.Unlocks)
            {
                auto* Type=U.LoadSynchronous();
                if (!Type || Unlocks.Contains(Type) || UFGSchematic::GetIsPlayerSpecific(Type))
                    return Reject(TEXT("Missing, player-specific or repeated world reward."));
                Unlocks.Add(Type);
            }
            for (const auto& Gate:Order.RequiredSchematics)
                if (!Gate.LoadSynchronous() || Unlocks.Contains(Gate.Get()))
                    return Reject(TEXT("Unresolved or self-granted milestone prerequisite."));
            if (!Order.NativePhase.IsNull() && !Order.NativePhase.LoadSynchronous())
                return Reject(TEXT("Missing phase prerequisite."));
            for (const auto& R:Order.RecipeUnlocks)
                if (!R.LoadSynchronous() || !InPlugin(*R.Get(),Owner))
                    return Reject(TEXT("Recipe rewards must belong to the profile provider."));
        }
        if (P->Orders.Num()>128 || P->Tiers.Num()>1024)
            return Reject(TEXT("Profile exceeds supported limits."));
        FOutpostProfileSelection Snapshot;
        Snapshot.Capture(D.Plugin,*P);
        FString Serialized;
        FOutpostProfileSelection::StaticStruct()->ExportText(Serialized,&Snapshot,nullptr,nullptr,PPF_None,nullptr);
        Payload+=TEXT("|")+Serialized;
    }
    if (OrderOwners)
    {
        const FTCHARToUTF8 Utf8(*Payload.ToLower());
        Hash=FMD5::HashBytes(reinterpret_cast<const uint8*>(Utf8.Get()),Utf8.Length());
    }
    else Hash=FMD5::HashAnsiString(*Payload.ToLower()); // Preserve pre-1.1 bindings.
    return true;
}
}

bool OutpostPolicy::ValidateTrack(const UOutpostProvider& D,const FFactoryResolvedPlan& Frozen,FString& Why,
    const TSet<FName>* ActiveIds)
{
    if (!D.Track.IsNone())
    {
        const auto Rows=Frozen.Track(D.Track);
        if (!Owns(D.Plugin,D.Track) || Rows.IsEmpty())
        { Why=TEXT("Missing or unowned progression track."); return false; }
        for (const auto* R:Rows)
        {
            if ((!R->Schematic.IsNull() && !R->Schematic.LoadSynchronous()) ||
                (R->Shipment!=EFactoryShipmentAction::None && UOutpostProviderLibrary::MotionIndex(R->Movement)==INDEX_NONE) ||
                (R->Shipment==EFactoryShipmentAction::NativePhase && R->NativePhase>5) ||
                (R->Shipment==EFactoryShipmentAction::TrialPhase && (!R->TrialPhaseClass.LoadSynchronous()
                    || R->ShipmentCost.IsEmpty() || !FMath::IsFinite(R->TrialPriorityOffset))) ||
                (R->Shipment==EFactoryShipmentAction::Order && (!D.Progression ||
                    !D.Progression->Orders.ContainsByPredicate([&](const auto& O){return O.Id==R->Order;}))))
            { Why=TEXT("Unresolved guide action ")+R->Id.ToString(); return false; }
            TSet<UClass*> Seen;
            for (const auto& Cost:R->ShipmentCost)
            {
                auto* Type=Cost.Item.LoadSynchronous();
                if (!Type || Cost.Amount<=0 || Seen.Contains(Type))
                { Why=TEXT("Invalid shipment cost ")+R->Id.ToString(); return false; }
                Seen.Add(Type);
            }
        }
    }
    for (const auto* P:{D.Building.Get(),D.Progression.Get()})
        if (P) for (FName Required:P->RequiredProviders)
            if (Required!=D.Plugin && !Frozen.Providers.Contains(Required) && (!ActiveIds || !ActiveIds->Contains(Required)))
            { Why=TEXT("Missing selected provider ")+Required.ToString(); return false; }
    return true;
}

void UOutpostProviderLibrary::Collect(UWorld& World)
{
    auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    TArray<FAssetData> Assets;
    Registry.GetAssetsByClass(UOutpostProvider::StaticClass()->GetClassPathName(),Assets,false);
    Assets.Sort([](const auto& A,const auto& B){return A.PackageName.LexicalLess(B.PackageName);});
    for (const auto& Asset:Assets)
    {
        FString Error;
        if (!RegisterOutpost(&World,Cast<UOutpostProvider>(Asset.GetAsset()),Error))
            UE_LOG(LogTemp,Error,TEXT("Outpost manifest %s: %s"),*Asset.PackageName.ToString(),*Error);
    }
}

bool UOutpostProviderLibrary::RegisterOutpost(const UObject* Context,const UOutpostProvider* Definition,FString& Error)
{
    Error.Reset();
    auto* World=Context?Context->GetWorld():nullptr;
    auto* Plan=World?World->GetSubsystem<UFactoryWorldPlan>():nullptr;
    auto* Store=World?World->GetSubsystem<UOutpostWorldSubsystem>():nullptr;
    const auto* Module=Cast<UModModule>(Context);
    const bool Dynamic=Definition && (Definition->HasAnyFlags(RF_Transient) || Definition->GetOutermost()==GetTransientPackage());
    if (!Plan || !Store || !Definition || Definition->Plugin.IsNone() || Definition->Selection.IsNone() ||
        !IPluginManager::Get().FindEnabledPlugin(Definition->Plugin.ToString()) ||
        (Definition->Selection!=Definition->Plugin && !OutpostPolicy::Owns(Definition->Plugin,Definition->Selection)) ||
        (Dynamic?(!Module || Module->GetOwnerModReference()!=Definition->Plugin):!OutpostPolicy::InPlugin(*Definition,Definition->Plugin)))
    { Error=TEXT("Outpost requires a mounted owner, selection and correctly rooted manifest."); return false; }
    if (Plan->GetPlan()) { Error=TEXT("Outpost registration is closed."); return false; }
    // An inactive offer contributes only a menu entry. Do not resolve its
    // patches, profile references or handlers in another provider's world.
    if (Definition->Selection!=UFactoryWorldPlan::StartupSelection())
    {
        if (!Definition->OfferSelection) return true;
        FFactoryProvider Offer;
        Offer.Pack.Id=FName(*(Definition->Plugin.ToString()+TEXT(".Outpost.Option.")+Definition->Selection.ToString()));
        Offer.Pack.Plugin=Definition->Plugin;
        Offer.Pack.AssetRoot=TEXT("/")+Definition->Plugin.ToString();
        Offer.Pack.Contract.Id=TEXT("FactoryParts.WorldPlan");
        Offer.Campaign=Definition->Selection;
        return Plan->RegisterProvider(Offer,Error);
    }
    auto* D=DuplicateObject<UOutpostProvider>(Definition,Store);
    if (Definition->Building) D->Building=DuplicateObject<UOutpostProfile>(Definition->Building,D,TEXT("BuildingSnapshot"));
    if (Definition->Progression) D->Progression=DuplicateObject<UOutpostProfile>(Definition->Progression,D,TEXT("ProgressionSnapshot"));
    FString Hash,Failure;
    const bool Valid=OutpostPolicy::ResolveDefinition(*D,Hash,Failure);
    if (!Valid) Hash=TEXT("invalid");
    const FString Prefix=D->Plugin.ToString()+TEXT(".Outpost.")+D->Selection.ToString();
    FFactoryProvider Pack;
    Pack.Pack.Id=FName(*Prefix);
    Pack.Pack.Plugin=D->Plugin;
    Pack.Pack.AssetRoot=TEXT("/")+D->Plugin.ToString();
    Pack.Pack.Contract.Id=TEXT("FactoryParts.WorldPlan");
    Pack.Pack.ContentRevision=FMath::Max(1,D->Revision);
    Pack.Pack.Requirements=D->Requirements;
    Pack.Pack.Requirements.AddDefaulted_GetRef().Id=TEXT("FactoryOutpost.Sites");
    if (D->OfferSelection) Pack.Campaign=D->Selection;
    else Pack.ExtendsCampaign=D->Selection;
    // An independent provider owns its own pack namespace. Extensions
    // reference the main provider's ordered rows and never duplicate them.
    if (D->OfferSelection) Pack.Pack.Id=D->Plugin;
    if (Valid) Pack.Definitions=D->Guide;
    auto& Row=Pack.Definitions.AddDefaulted_GetRef();
    Row.Id=FName(*(Prefix+TEXT(".Binding.")+Hash));
    Row.Handler=FName(*(Prefix+TEXT(".Activate")));
    Row.bEntry=true;
    Row.Layout=TEXT("FactoryOutpost.Layout.Rift");
    if (!Plan->RegisterProvider(Pack,Error)) return false;
    if (Store->Candidates.Contains(Row.Id)) { Error=Failure; return Valid; }
    const FName Id=Row.Id;
    Store->Candidates.Add(Id,D);
    const TWeakObjectPtr<UOutpostWorldSubsystem> Weak(Store);
    FFactoryHandler Handler;
    Handler.Owner=Pack.Pack.Id;
    Handler.Id=Row.Handler;
    Handler.Prepare=[Weak,Plan,Id,Failure](const auto&,FString& Why)
    {
        const auto* S=Weak.Get();
        const auto* Frozen=Plan->GetPlan();
        if (!S || !Frozen || !Failure.IsEmpty()) { Why=Failure.IsEmpty()?TEXT("Missing Outpost world."):Failure; return false; }
        int32 Count=0;
        for (const auto& Pair:S->Candidates) if (Frozen->Find(Pair.Key)) ++Count;
        const auto* Def=S->Candidates.FindRef(Id).Get();
        if (Count!=1 || !Def || Frozen->Stamp.Campaign!=Def->Selection)
        { Why=TEXT("Exactly one selected Outpost policy is required."); return false; }
        if (!Def->OfferSelection && !Frozen->Providers.Contains(Def->Plugin))
        { Why=TEXT("The selected campaign does not own the Outpost extension."); return false; }
        return OutpostPolicy::ValidateTrack(*Def,*Frozen,Why);
    };
    Handler.Apply=[Weak,Id,Hash](const auto&,FString& Why)
    {
        auto* S=Weak.Get();
        auto* Registry=S?S->GetWorld()->GetSubsystem<UOutpostProviderRegistry>():nullptr;
        return Registry && Registry->ArmLegacy(S->Candidates.FindRef(Id),Hash,Why);
    };
    Handler.Undo=[Weak,Hash](const auto&)
    {
        if (auto* S=Weak.Get())
            if (auto* Registry=S->GetWorld()->GetSubsystem<UOutpostProviderRegistry>();Registry && Registry->State.Fingerprint==Hash)
                Registry->Undo();
    };
    if (!Plan->RegisterHandler(MoveTemp(Handler),Error)) return false;
    Error=Failure;
    return Valid;
}

const UOutpostProvider* UOutpostProviderLibrary::Active(const UObject* Context)
{
    auto* World=Context?Context->GetWorld():nullptr;
    const auto* S=World?World->GetSubsystem<UOutpostWorldSubsystem>():nullptr;
    return S?S->ActiveProvider.Get():nullptr;
}

FString UOutpostProviderLibrary::ActiveFingerprint(const UObject* Context)
{
    auto* World=Context?Context->GetWorld():nullptr;
    const auto* S=World?World->GetSubsystem<UOutpostWorldSubsystem>():nullptr;
    return S?S->ActiveHash:FString();
}

bool UOutpostProviderLibrary::RequestOrder(APlayerController* LocalPlayer,FName OrderId)
{
    auto* Controller=Cast<AFGPlayerController>(LocalPlayer);
    if (!IsValid(Controller) || !Controller->IsLocalController() || OrderId.IsNone() || OrderId.ToString().Len()>128)
        return false;
    auto* Remote=Controller->GetRemoteCallObjectOfClass<UOutpostSettingsRemoteCall>();
    if (!Remote) return false;
    Remote->ServerSubmitOrder(OrderId.ToString());
    return true;
}

int32 UOutpostProviderLibrary::MotionIndex(FName Movement)
{
    for (int32 I=1;I<=UOutpostLayoutLibrary::GetMotionStageCount();++I)
        if (Movement==FName(*FString::Printf(TEXT("FactoryOutpost.Rift.Motion.%d"),I))) return I;
    return INDEX_NONE;
}

TArray<FFactoryDefinition> UOutpostProviderLibrary::ResolvedGuide(const UObject* Context)
{
    auto* World=Context?Context->GetWorld():nullptr;
    const auto* Registry=World?World->GetSubsystem<UOutpostProviderRegistry>():nullptr;
    return Registry?Registry->GetGuide():TArray<FFactoryDefinition>{};
}

EOutpostControl UOutpostProviderLibrary::Control(const UObject* Context,bool Hub)
{
    if (const auto* D=Active(Context)) return Hub?D->HubControl:D->RiftControl;
    return UOutpostCampaignSite::HasRecipeProvider(Context)?EOutpostControl::Provider:EOutpostControl::Native;
}
