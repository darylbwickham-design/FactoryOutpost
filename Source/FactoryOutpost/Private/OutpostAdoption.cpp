#include "OutpostWorldState.h"
#include "OutpostCampaignSite.h"
#include "OutpostCarrierComponent.h"
#include "OutpostDeckGeometry.h"
#include "OutpostProfileLibrary.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGFactoryConnectionComponent.h"
#include "FGPowerConnectionComponent.h"
#include "GameFramework/Pawn.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"

static bool NativeClass(const AFGBuildable* Building,bool Hub)
{
    static constexpr const TCHAR* NativeHub=TEXT("/Game/FactoryGame/Buildable/Factory/TradingPost/Build_TradingPost.Build_TradingPost_C");
    static constexpr const TCHAR* NativeRift=TEXT("/Game/FactoryGame/Buildable/Factory/SpaceElevator/Build_SpaceElevator.Build_SpaceElevator_C");
    return Building->GetClass()->GetPathName()==(Hub?NativeHub:NativeRift);
}

static bool HasConnections(AFGBuildable* Building)
{
    TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(Building);
    for (const auto* Port:Ports)
        if (Port->IsConnected() || Port->GetConnection()) return true;
    TInlineComponentArray<UFGPowerConnectionComponent*> Power(Building);
    for (const auto* Port:Power)
        if (Port->GetNumConnections()>0 || Port->GetNumHiddenConnections()>0) return true;
    return false;
}

bool AOutpostWorldState::AdoptVanillaBuilding(AFGBuildable* Building,bool Preview,TArray<FString>& Errors)
{
    Errors.Reset();
    if (!HasAuthority() || !SupportsWorldPlan() || SaveSchema!=1 || ApplyingRules || SubmittingOrder || UOutpostCampaignSite::HasRecipeProvider(this))
    {
        Errors.Add(TEXT("Adoption requires the standalone world authority and a supported save."));
        return false;
    }
    const auto* Profile=GetBuildingProfile();
    const auto Plugin=IPluginManager::Get().FindPlugin(TEXT("FactoryOutpost"));
    if (!Profile || !Profile->ConstructionBills.IsEmpty() ||
        !Plugin || IFileManager::Get().FileSize(*(Plugin->GetContentDir()/TEXT("Lance.bin")))!=349011796)
    {
        Errors.Add(TEXT("Restore the Vanilla building preset and install the complete Factory Outpost package before adoption."));
        return false;
    }
    const auto* Vanilla=UOutpostProfileLibrary::MakeVanillaProfile(this);
    for (uint8 Index=0;Index<=static_cast<uint8>(EOutpostFeature::SharedDockMarker);++Index)
    {
        const auto Feature=static_cast<EOutpostFeature>(Index);
        if (Profile->IsFeatureEnabled(Feature)!=Vanilla->IsFeatureEnabled(Feature))
        {
            Errors.Add(TEXT("Apply Vanilla building rules before adopting an existing site."));
            return false;
        }
    }
    for (const auto& Anchor:UOutpostLayoutLibrary::GetConveyorAnchors(100.f))
        if (!Profile->IsInputEnabled(Anchor.Id))
        {
            Errors.Add(TEXT("Enable all six native inputs before adopting an existing site."));
            return false;
        }
    const bool Hub=IsValid(Building) && Building->IsA<AFGBuildableTradingPost>();
    if (!IsValid(Building) || Building->GetWorld()!=GetWorld() || !NativeClass(Building,Hub) ||
        Building->GetIsDismantled() || Building->IsAboutToBeDismantled() || Building->IsBuildableInsideBlueprintDesigner() ||
        Building->FindComponentByClass<UOutpostCarrierComponent>() || AdoptedBuildings.Contains(Building))
    {
        Errors.Add(TEXT("Aim at a completed stock HUB or Space Elevator that has not already been adopted."));
        return false;
    }
    if (auto* Elevator=Cast<AFGBuildableSpaceElevator>(Building))
        if (Elevator->GetSpaceElevatorState()!=ESpaceElevatorState::ESES_Load || !Elevator->GetInteractingPlayers().IsEmpty())
        {
            Errors.Add(TEXT("Finish the current elevator send and close its terminal."));
            return false;
        }

    if (Hub && !OutpostEntrances(*Building,OutpostDeckFrame(*Building),nullptr))
    {
        Errors.Add(TEXT("The two entrance landings require clear, reachable terrain or foundations at this anchor."));
        return false;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OutpostAdoption),false,Building);
    if (HasConnections(Building))
        Errors.Add(TEXT("Disconnect the building's belts, lifts and power connections before adoption."));
    for (TActorIterator<AFGBuildable> It(GetWorld());It;++It)
    {
        if (It->GetParentBuildableActor()!=Building && It->GetOwner()!=Building) continue;
        Query.AddIgnoredActor(*It);
        if (HasConnections(*It))
            Errors.Add(FString::Printf(TEXT("Disconnect the integrated facility %s before adoption."),*It->GetName()));
    }
    if (!Errors.IsEmpty()) return false;

    const FTransform Pose=Building->GetActorTransform();
    for (const auto& Row:UOutpostLayoutLibrary::GetBuildingClearance(Hub,Profile))
    {
        if (!Row.IsValid()) continue;
        const FTransform Box=Row.RelativeTransform*Pose;
        const FVector Centre=Box.TransformPosition(Row.ClearanceBox.GetCenter());
        const FVector Extent=Row.ClearanceBox.GetExtent().ComponentMax(FVector(2.));
        TArray<FOverlapResult> Hits;
        GetWorld()->OverlapMultiByObjectType(Hits,Centre,Box.GetRotation(),FCollisionObjectQueryParams::AllObjects,
            FCollisionShape::MakeBox(Extent),Query);
        for (const auto& Hit:Hits)
        {
            const auto* Other=Hit.GetActor();
            if (Other && (Other->IsA<AFGBuildable>() || Other->IsA<APawn>()))
                Errors.AddUnique(FString::Printf(TEXT("New platform clearance overlaps %s."),*Other->GetName()));
        }
    }
    if (!Errors.IsEmpty()) return false;
    if (Preview) return true;
    AdoptedBuildings.Add(Building);
    RestoreAdoptedBuildings();
    ForceNetUpdate();
    return true;
}

void AOutpostWorldState::RestoreAdoptedBuildings()
{
    if (SaveSchema!=1 || !SupportsWorldPlan() || UOutpostCampaignSite::HasRecipeProvider(this)) return;
    for (auto& Building:AdoptedBuildings)
    {
        if (!IsValid(Building) || Building->GetIsDismantled() || Building->FindComponentByClass<UOutpostCarrierComponent>())
            continue;
        auto* Carrier=NewObject<UOutpostCarrierComponent>(Building,NAME_None,RF_Transient);
        Building->AddInstanceComponent(Carrier);
        Carrier->RegisterComponent();
    }
}
