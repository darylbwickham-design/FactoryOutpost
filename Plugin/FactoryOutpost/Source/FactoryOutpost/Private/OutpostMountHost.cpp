#include "OutpostMountHost.h"
#include "OutpostWorldState.h"

void UOutpostMountHost::AttachToSite(AActor* Site)
{
    if (!IsValid(Site) || Site->FindComponentByClass<UOutpostMountHost>()) return;
    auto* Host = NewObject<UOutpostMountHost>(Site, NAME_None, RF_Transient);
    Site->AddInstanceComponent(Host);
    Host->RegisterComponent();
}

void UOutpostMountHost::EndPlay(EEndPlayReason::Type Reason)
{
    if (Reason == EEndPlayReason::Destroyed)
        if (auto* State = AOutpostWorldState::Get(this)) State->RetireMountSite(GetOwner());
    Super::EndPlay(Reason);
}

FGuid UOutpostMountHost::GetFactorySiteId_Implementation() const
{
    const auto* State = AOutpostWorldState::Get(this);
    return State ? State->MountSiteFor(GetOwner()) : FGuid();
}

TArray<FFactorySeat> UOutpostMountHost::QueryFactorySeats_Implementation() const
{
    const auto* State = AOutpostWorldState::Get(this);
    return State ? State->QueryMountSeats(GetOwner()) : TArray<FFactorySeat>();
}

bool UOutpostMountHost::TryHoldFactorySeat_Implementation(const FFactoryMountRequest& Request,
                                                         FGuid& Hold, FText& Failure)
{
    if (auto* State = AOutpostWorldState::Get(this))
        return State->HoldMountSeat(GetOwner(), Request, Hold, Failure);
    Hold.Invalidate();
    Failure = NSLOCTEXT("FactoryOutpost", "MountsUnavailable", "The site's mount service is unavailable.");
    return false;
}

bool UOutpostMountHost::CommitFactorySeat_Implementation(FGuid Hold, AActor* Equipment)
{
    auto* State = AOutpostWorldState::Get(this);
    return State && State->CommitMountSeat(GetOwner(), Hold, Equipment);
}

void UOutpostMountHost::CancelFactoryHold_Implementation(FGuid Hold)
{
    if (auto* State = AOutpostWorldState::Get(this)) State->CancelMountSeat(GetOwner(), Hold);
}

bool UOutpostMountHost::ReleaseFactorySeat_Implementation(FName Seat, AActor* Equipment)
{
    auto* State = AOutpostWorldState::Get(this);
    return State && State->ReleaseSocket(State->MountSiteFor(GetOwner()), Seat, Equipment);
}
