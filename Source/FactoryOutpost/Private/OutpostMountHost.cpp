#include "OutpostMountHost.h"
#include "OutpostWorldState.h"

void UOutpostMountHost::AttachToSite(AActor* Site)
{
    if (!IsValid(Site) || Site->FindComponentByClass<UOutpostMountHost>()) return;
    auto* Bridge = UOutpostPlan::Bridge();
    UClass* Type = Bridge ? Bridge->MountClass() : StaticClass();
    if (!ensure(Type && Type->IsChildOf(StaticClass()))) return;
    auto* Host = NewObject<UOutpostMountHost>(Site, Type, NAME_None, RF_Transient);
    Site->AddInstanceComponent(Host);
    Host->RegisterComponent();
}

void UOutpostMountHost::EndPlay(EEndPlayReason::Type Reason)
{
    if (Reason == EEndPlayReason::Destroyed)
        if (auto* State = AOutpostWorldState::Get(this)) State->RetireMountSite(GetOwner());
    Super::EndPlay(Reason);
}

FGuid UOutpostMountHost::GetOutpostSiteId() const
{
    const auto* State = AOutpostWorldState::Get(this);
    return State ? State->MountSiteFor(GetOwner()) : FGuid();
}

TArray<FOutpostSeat> UOutpostMountHost::QueryOutpostSeats() const
{
    const auto* State = AOutpostWorldState::Get(this);
    return State ? State->QueryMountSeats(GetOwner()) : TArray<FOutpostSeat>();
}

bool UOutpostMountHost::TryHoldOutpostSeat(const FOutpostMountRequest& Request,
                                                         FGuid& Hold, FText& Failure)
{
    if (auto* State = AOutpostWorldState::Get(this))
        return State->HoldMountSeat(GetOwner(), Request, Hold, Failure);
    Hold.Invalidate();
    Failure = NSLOCTEXT("FactoryOutpost", "MountsUnavailable", "The site's mount service is unavailable.");
    return false;
}

bool UOutpostMountHost::CommitOutpostSeat(FGuid Hold, AActor* Equipment)
{
    auto* State = AOutpostWorldState::Get(this);
    return State && State->CommitMountSeat(GetOwner(), Hold, Equipment);
}

void UOutpostMountHost::CancelOutpostHold(FGuid Hold)
{
    if (auto* State = AOutpostWorldState::Get(this)) State->CancelMountSeat(GetOwner(), Hold);
}

bool UOutpostMountHost::ReleaseOutpostSeat(FName Seat, AActor* Equipment)
{
    auto* State = AOutpostWorldState::Get(this);
    return State && State->ReleaseSocket(State->MountSiteFor(GetOwner()), Seat, Equipment);
}
