#include "OutpostGameWorldModule.h"
#include "OutpostProvider.h"
#include "OutpostProviderRegistry.h"
#include "OutpostWorldState.h"
#include "OutpostSettingsRemoteCall.h"
#include "OutpostPlan.h"
#include "OutpostCampaignSite.h"
#include "OutpostLayoutLibrary.h"

UOutpostGameWorldModule::UOutpostGameWorldModule()
{
    bRootModule = true;
    ModSubsystems.Add(AOutpostWorldState::StaticClass());
    mChatCommands.Add(AOutpostSettingsCommand::StaticClass());
}

void UOutpostGameWorldModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
    auto* Coordinator = GetWorld()->GetSubsystem<UOutpostPlan>();
    FString Error;
    if (Coordinator && Phase == ELifecyclePhase::CONSTRUCTION)
    {
        if (auto* Bridge = UOutpostPlan::Bridge())
        {
            TArray<FOutpostSetting> Fields;
            AOutpostWorldState::BindSettings(Fields, [this] { return AOutpostWorldState::Get(GetWorld()); });
            Bridge->Settings(GetWorld(),MoveTemp(Fields));
        }
        auto Provider = UOutpostPlan::NativeProvider(GetOwnerModReference(), TEXT("FactoryOutpost.Sites"));
        auto& Rift = Provider.Definitions.AddDefaulted_GetRef();
        Rift.Id = TEXT("FactoryOutpost.Layout.Rift");
        Rift.bEntry = true;
        // Legacy v1 plan identity. The stamp hashes these values. The actual
        // pose-dependent obstruction is exposed separately by GetSettledBoxes.
        Rift.Bounds = FBox(FVector(-4000., -4000., -500.), FVector(4000., 4000., 20000.));
        for (const auto& Port : UOutpostLayoutLibrary::GetConveyorAnchors(100.f)) Rift.PhysicalPorts.Add(Port.Id);
        if (Coordinator->RegisterProvider(Provider, Error))
        {
            UOutpostProviderLibrary::Collect(*GetWorld());
            GetWorld()->GetSubsystem<UOutpostProviderRegistry>()->Collect(Error);
        }
    }
    if (Coordinator && Phase == ELifecyclePhase::INITIALIZATION &&
        !Coordinator->Finish(Error) && Error.IsEmpty()) Error=TEXT("Outpost setup failed.");
    if (!Error.IsEmpty()) UE_LOG(LogTemp, Error, TEXT("Factory Outpost world plan: %s"), *Error);
    Super::DispatchLifecycleEvent(Phase);
}

