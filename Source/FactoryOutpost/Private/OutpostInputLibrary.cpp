#include "OutpostInputLibrary.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "FGFactoryConnectionComponent.h"

bool UOutpostInputLibrary::MoveInputs(AFGBuildableSpaceElevator* Elevator,
    const TArray<FOutpostAnchor>& Anchors, const FTransform& Frame, TArray<FString>& Errors)
{
    Errors.Reset();
    if (!Elevator || !Elevator->HasAuthority())
    { Errors.Add(TEXT("An authoritative elevator is required.")); return false; }
    TInlineComponentArray<UFGFactoryConnectionComponent*> Ports;
    Elevator->GetComponents(Ports);
    Ports.RemoveAll([](const auto* Port) { return Port->GetDirection() != EFactoryConnectionDirection::FCD_INPUT; });
    UFGFactoryConnectionComponent::SortComponentList(Ports);
    if (Ports.Num() != 6 || Anchors.Num() != 6)
        Errors.Add(TEXT("Six native inputs and six anchors are required."));
    if (Ports.Num() == 6 && Anchors.Num() == 6)
        for (int32 I = 0; I < 6; ++I)
        {
            const auto* Other = Ports[I]->GetConnection();
            const auto Desired = UOutpostLayoutLibrary::ToWorld(Anchors[I], Frame);
            // A saved belt already ends at the authored face. Restore its component transform
            // without disconnecting it. A real relocation still requires disconnection.
            if (Ports[I]->IsConnected() && (!Other
                || !Other->GetConnectorLocation().Equals(Desired.GetLocation(), 1.)
                || FVector::DotProduct(Other->GetConnectorNormal(), Desired.GetUnitAxis(EAxis::X)) > -.99))
                Errors.Add(TEXT("Disconnect the conveyor before relocating input ") + Anchors[I].Id.ToString());
        }
    TSet<FName> Ids;
    for (const auto& Anchor : Anchors)
    {
        if (Anchor.Id.IsNone() || Ids.Contains(Anchor.Id)) Errors.Add(TEXT("Input IDs must be unique."));
        Ids.Add(Anchor.Id);
        if (Anchor.LocalTransform.ContainsNaN()) Errors.Add(TEXT("Invalid input transform."));
        if (!Anchor.LocalTransform.GetScale3D().Equals(FVector::OneVector)) Errors.Add(TEXT("Input anchors cannot be scaled."));
    }
    if (Frame.ContainsNaN()) Errors.Add(TEXT("Invalid deck frame."));
    if (!Frame.GetScale3D().Equals(FVector::OneVector)) Errors.Add(TEXT("The deck frame cannot be scaled."));
    if (!Errors.IsEmpty()) return false;
    for (int32 I = 0; I < Ports.Num(); ++I)
    {
        Ports[I]->SetMobility(EComponentMobility::Movable);
        Ports[I]->SetWorldTransform(UOutpostLayoutLibrary::ToWorld(Anchors[I], Frame));
    }
    return true;
}
