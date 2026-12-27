#include "Modules/ModuleManager.h"
#include "Buildables/FGBuildableHubTerminal.h"
#include "OutpostDeckGeometry.h"
#include "OutpostDisplay.h"
#include "OutpostSettingsRemoteCall.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Engine/StaticMesh.h"
#include "Patching/NativeHookManager.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "OutpostCarrierComponent.h"
#include "OutpostCampaignFoundation.h"
#include "Creature/Enemy/FGCrabHatcher.h"
#include "OutpostPreviewComponent.h"
#include "OutpostWorldState.h"
#include "OutpostProvider.h"
#include "FGUseableInterface.h"
#include "FGCharacterPlayer.h"
#include "Hologram/FGBuildableHologram.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableFoundation.h"
#include "Engine/World.h"
#include "FGConstructDisqualifier.h"
#include "FGDismantleInterface.h"
#include "FGOutlineComponent.h"
#include "Components/StaticMeshComponent.h"

class FFactoryOutpostModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
#if !WITH_EDITOR
        WildlifeHook=SUBSCRIBE_METHOD(AFGCrabHatcher::SpawnBabyCrab,
            [](auto& Scope, AFGCrabHatcher* Hatcher)
            {
                if (AOutpostCampaignFoundation::IsCoveredHatcher(Hatcher)) Scope.Override(nullptr);
            });
        PreviewHook=SUBSCRIBE_METHOD(AFGHologram::ValidatePlacementAndCost,
            [](auto& Scope,AFGHologram* Hologram,UFGInventoryComponent* Inventory)
            {
                auto* Preview=Cast<AFGBuildableHologram>(Hologram);
                if (!Preview ||
                    !UOutpostPreviewComponent::IsOutpostPreview(Preview)) return;

                // The Rift rests on its central base or on the aligned Outpost deck.
                // The stock elevator's leg locations don't describe those supports.
                auto* Dock=UOutpostPreviewComponent::DockTarget(Preview);
                const bool Platform=Preview->GetBuildClass()->IsChildOf(AFGBuildableTradingPost::StaticClass());
                const auto* State=AOutpostWorldState::Get(Preview);
                const bool TerrainFits=!Platform || UOutpostLayoutLibrary::FitPlatformToTerrain(*Preview,
                    State?State->GetBuildingProfile():nullptr, !Preview->IsHologramLocked());
                // Set clearance before native validation and colour the ghost from the
                // result of this pass, including server-side validation.
                UOutpostPreviewComponent::Prepare(Hologram);
                if (!TerrainFits)
                {
                    Scope(Hologram,Inventory);
                    Preview->AddConstructDisqualifier(UFGCDInvalidPlacement::StaticClass());
                    UOutpostPreviewComponent::Refresh(Hologram);
                    return;
                }
                bool Supported=Dock!=nullptr;
                if (!Supported)
                {
                    const FVector Centre=Preview->GetActorLocation();
                    FHitResult Hit;
                    if (Preview->GetWorld()->LineTraceSingleByChannel(Hit,Centre+FVector(0,0,190),
                        Centre-FVector(0,0,Platform?1800:220),ECC_Visibility,
                        FCollisionQueryParams(SCENE_QUERY_STAT(RiftSupport),false,Preview))
                        && Hit.ImpactNormal.Z>=(Platform?.55:.8661) && Hit.GetComponent())
                        Supported=Cast<AFGBuildableFoundation>(Hit.GetActor()) ||
                            (!Cast<AFGBuildable>(Hit.GetActor()) && Hit.GetComponent()->Mobility==EComponentMobility::Static);
                }
                if (Supported)
                {
                    // UpdateHologramPlacement can already have recorded a floor failure.
                    const auto ClearStockFloor=[&]()
                    {
                        TArray<TSubclassOf<UFGConstructDisqualifier>> Reasons;
                        Preview->GetConstructDisqualifiers(Reasons);
                        if (Reasons.Remove(UFGCDInvalidFloor::StaticClass()))
                        {
                            Preview->ResetConstructDisqualifiers();
                            for (const auto& Reason:Reasons) Preview->AddConstructDisqualifier(Reason);
                        }
                    };
                    ClearStockFloor();
                    const bool Required=Preview->GetNeedsValidFloor();
                    Preview->SetNeedsValidFloor(false);
                    Scope(Hologram,Inventory);
                    Preview->SetNeedsValidFloor(Required);
                    ClearStockFloor();
                }
                else Scope(Hologram,Inventory);
                UOutpostPreviewComponent::Refresh(Hologram);
            });
        CommitDismantleHook = SUBSCRIBE_METHOD(IFGDismantleInterface::Execute_Dismantle,
            [](auto& Scope, UObject* Target)
            {
                if (const auto* Actor = Cast<AActor>(Target); IsValid(Actor) && Actor->HasAuthority())
                    if (auto* Carrier = Actor->FindComponentByClass<UOutpostCarrierComponent>())
                        Carrier->BeginDismantle();
            });
        TeardownHandle = FWorldDelegates::OnWorldBeginTearDown.AddStatic(&FFactoryOutpostModule::ReleaseWorldDisplays);
        PhaseInputHandle = FWorldDelegates::OnWorldPostActorTick.AddStatic(&FFactoryOutpostModule::PollPhaseInput);
        PackHook=SUBSCRIBE_METHOD_AFTER(IFGDismantleInterface::Execute_GetChildDismantleActors,
            [](const UObject* Target, TArray<AActor*>& Children)
            {
                if (const auto* Hub=Cast<AFGBuildableTradingPost>(Target))
                    UOutpostCarrierComponent::IncludeDockedRift(Hub,Children);
            });
        UseHook=SUBSCRIBE_METHOD(IFGUseableInterface::Execute_OnUse,
            [](auto& Scope,UObject* Object,AFGCharacterPlayer* Player,const FUseState& Use)
            {
                auto* Desk=Cast<AFGBuildableHubTerminal>(Object);
                AActor* Owner=Desk?static_cast<AActor*>(Desk->GetTradingPost()):static_cast<AActor*>(Cast<AFGBuildableSpaceElevator>(Object));
                if (!IsValid(Owner) || !Owner->FindComponentByClass<UOutpostCarrierComponent>()) return;
                const auto Policy=UOutpostProviderLibrary::Control(Owner,Desk!=nullptr);
                if (Policy==EOutpostControl::Native) return;
                Scope.Cancel();
                auto* State=AOutpostWorldState::Get(Owner);
                if (Policy!=EOutpostControl::Provider || !State || !State->SupportsWorldPlan() || !IsValid(Player)) return;
                const auto Frame=FTransform(FVector(0,0,135.))*Owner->GetActorTransform();
                if (AOutpostCampaignFoundation::TargetTerminal(Cast<APlayerController>(Player->GetController()),Frame,true)==(Desk?1:2))
                    State->OnTerminalUsed.Broadcast(Player,Owner,Desk!=nullptr);
            });
        LaunchHook=SUBSCRIBE_METHOD(AFGBuildableSpaceElevator::StartSpaceElevatorUpgradeTimer,
            [](auto& Scope,AFGBuildableSpaceElevator* Elevator,float Duration)
            {
                if (Elevator->FindComponentByClass<UOutpostCarrierComponent>() &&
                    UOutpostProviderLibrary::Control(Elevator,false)!=EOutpostControl::Native) Scope.Cancel();
            });
        ManualPaymentHook = SUBSCRIBE_METHOD(AFGBuildableSpaceElevator::PayOffFromInventory,
            [](auto& Scope, AFGBuildableSpaceElevator* Elevator, UFGInventoryComponent* Inventory, int32 Slot)
            {
                const auto* Carrier = Elevator->FindComponentByClass<UOutpostCarrierComponent>();
                if (Carrier && UOutpostProviderLibrary::Control(Elevator,false)!=EOutpostControl::Native) { Scope.Cancel(); return; }
                if (Carrier && !Carrier->IsFeatureEnabled(EOutpostFeature::ManualDelivery)
                    && !(Carrier->IsLinkedDeliveryInProgress() && Carrier->IsFeatureEnabled(EOutpostFeature::LinkedStorage))) Scope.Cancel();
            });
        RiftOutlineHook = SUBSCRIBE_METHOD(UFGOutlineComponent::ShowOutline,
            [](auto& Scope, UFGOutlineComponent* Outline, AActor* Target, EOutlineColor Color,
                bool CreateDefaultProxies, bool OnlyHighlightProxies)
            {
                if (auto* Terminal=Cast<AFGBuildableHubTerminal>(Target))
                {
                    TInlineComponentArray<UBoxComponent*> Boxes(Terminal);
                    for (auto* Box:Boxes)
                    {
                        if (!Box->ComponentHasTag(TEXT("FactoryOutpost.HubDesk"))) continue;
                        const FName Key(TEXT("FactoryOutpost.DeskOutline"));
                        if (Color!=EOutlineColor::OC_USABLE) { Outline->RemoveOutlineProxy(Target,Key); return; }
                        const auto* Hub = Terminal->GetTradingPost();
                        if (!Hub) return;
                        static TWeakObjectPtr<UStaticMesh> DeskMesh;
                        if (!DeskMesh.IsValid()) DeskMesh = LoadObject<UStaticMesh>(nullptr,
                            TEXT("/FactoryOutpost/Models/SM_V22HubTerminalOutline.SM_V22HubTerminalOutline"));
                        if (!DeskMesh.IsValid()) return;
                        Scope(Outline,Target,Color,false,true);
                        if (auto* Proxy=Outline->FindOrAddOutlineProxy(Target,Key))
                        {
                            Proxy->SetStaticMesh(DeskMesh.Get());
                            Proxy->SetWorldTransform(OutpostDeckFrame(*Hub));
                        }
                        return;
                    }
                }
                if (!Cast<AFGBuildableSpaceElevator>(Target)) return;
                static const FName ConsoleProxy(TEXT("FactoryOutpost.RiftConsole"));
                if (Color != EOutlineColor::OC_USABLE)
                {
                    Outline->RemoveOutlineProxy(Target, ConsoleProxy);
                    return;
                }
                const auto* Carrier = Target->FindComponentByClass<UOutpostCarrierComponent>();
                if (!Carrier || !Carrier->IsModelReady() || Carrier->IsBeingRemoved()) return;
                TInlineComponentArray<UStaticMeshComponent*> Meshes(Target);
                for (const auto* Mesh : Meshes)
                {
                    if (!Mesh->ComponentHasTag(TEXT("FactoryOutpost.Console")) || !Mesh->IsVisible()) continue;
                    Scope(Outline, Target, Color, false, true);
                    if (auto* Proxy = Outline->FindOrAddOutlineProxy(Target, ConsoleProxy))
                    {
                        Proxy->SetStaticMesh(Mesh->GetStaticMesh());
                        Proxy->SetWorldTransform(Mesh->GetComponentTransform());
                    }
                    return;
                }
            });
#endif
    }
    virtual void ShutdownModule() override
    {
#if !WITH_EDITOR
        FWorldDelegates::OnWorldBeginTearDown.Remove(TeardownHandle);
        FWorldDelegates::OnWorldPostActorTick.Remove(PhaseInputHandle);
        UNSUBSCRIBE_METHOD(IFGDismantleInterface::Execute_Dismantle, CommitDismantleHook);
        UNSUBSCRIBE_METHOD(AFGCrabHatcher::SpawnBabyCrab,WildlifeHook);
        UNSUBSCRIBE_METHOD(AFGHologram::ValidatePlacementAndCost,PreviewHook);
        UNSUBSCRIBE_METHOD(UFGOutlineComponent::ShowOutline,RiftOutlineHook);
        UNSUBSCRIBE_METHOD(IFGDismantleInterface::Execute_GetChildDismantleActors,PackHook);
        UNSUBSCRIBE_METHOD(AFGBuildableSpaceElevator::PayOffFromInventory, ManualPaymentHook);
        UNSUBSCRIBE_METHOD(AFGBuildableSpaceElevator::StartSpaceElevatorUpgradeTimer,LaunchHook);
        UNSUBSCRIBE_METHOD(IFGUseableInterface::Execute_OnUse,UseHook);
#endif
    }
private:
    static void ReleaseWorldDisplays(UWorld* World)
    {
        if (!World || !World->IsGameWorld()) return;
        for (TActorIterator<AOutpostDisplay> Display(World); Display; ++Display)
            Display->ReleaseRig();
    }

    static void PollPhaseInput(UWorld* World, ELevelTick TickType, float DeltaSeconds)
    {
        if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer) return;
        auto* PC = World->GetFirstPlayerController();
        if (!PC || !PC->IsLocalController() || PC->IsPaused() || PC->ShouldShowMouseCursor() || !PC->GetPawn()) return;
        if (!PC->IsInputKeyDown(EKeys::LeftControl) && !PC->IsInputKeyDown(EKeys::RightControl)) return;
        FKey Pressed;
        for (const auto& Key : {EKeys::PageUp, EKeys::PageDown, EKeys::Home, EKeys::Insert, EKeys::End, EKeys::F10})
            if (PC->WasInputKeyJustPressed(Key)) { Pressed = Key; break; }
        if (!Pressed.IsValid() || !UOutpostPhaseOptions::IsEnabled(World)) return;
        UOutpostCarrierComponent* Nearest = nullptr;
        double Best = FMath::Square(4200.);
        for (TActorIterator<AFGBuildableSpaceElevator> It(World); It; ++It)
        {
            auto* Carrier = It->FindComponentByClass<UOutpostCarrierComponent>();
            const double Distance = FVector::DistSquared(PC->GetPawn()->GetActorLocation(), It->GetActorLocation());
            if (!Carrier || Carrier->IsBeingRemoved() || Distance >= Best) continue;
            Best = Distance;
            Nearest = Carrier;
        }
        if (Nearest) Nearest->PreviewPhase(Pressed);
    }
    FDelegateHandle CommitDismantleHook, PhaseInputHandle, TeardownHandle;
    FDelegateHandle ManualPaymentHook,UseHook,LaunchHook;
    FDelegateHandle PreviewHook,PackHook,WildlifeHook,RiftOutlineHook;
};
IMPLEMENT_MODULE(FFactoryOutpostModule, FactoryOutpost)
