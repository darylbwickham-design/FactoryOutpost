#include "OutpostLayoutLibrary.h"
#include "Buildables/FGBuildable.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Hologram/FGHologram.h"

namespace { constexpr float MotionEnds[]={0.f,22.f,44.f,66.f,96.f,126.f,166.f,206.f,252.f}; }

int32 UOutpostLayoutLibrary::GetMotionStageCount() { return UE_ARRAY_COUNT(MotionEnds)-1; }
float UOutpostLayoutLibrary::GetMotionEnd(int32 Stage)
{
    return MotionEnds[FMath::Clamp(Stage,0,GetMotionStageCount())];
}
#include "OutpostProfile.h"

TArray<FOutpostAnchor> UOutpostLayoutLibrary::GetConveyorAnchors(float ConnectorHeight)
{
    TArray<FOutpostAnchor> Result;
    const float Y[] = {-1550.f, -1150.f, -750.f, 750.f, 1150.f, 1550.f};
    for (int32 I = 0; I < 6; ++I)
    {
        FOutpostAnchor Anchor;
        Anchor.Id = FName(*FString::Printf(TEXT("factoryoutpost.input.%02d"), I + 1));
        Anchor.LocalTransform = FTransform(FRotator(0.f, 180.f, 0.f), FVector(-4200.f, Y[I], ConnectorHeight));
        Result.Add(Anchor);
    }
    return Result;
}

TArray<FOutpostAnchor> UOutpostLayoutLibrary::GetWorkshopAnchors()
{
    TArray<FOutpostAnchor> Result;
    const float Y[] = {1480.f, 888.f, 296.f, -296.f, -888.f, -1480.f};
    for (int32 I = 0; I < 12; ++I)
    {
        FOutpostAnchor Anchor;
        Anchor.Id = FName(*FString::Printf(TEXT("factoryoutpost.pad.%02d"), I + 1));
        Anchor.LocalTransform = FTransform(FRotator(0.f, 180.f, 0.f),
            FVector(I < 6 ? -2642.7f : -3187.5f, Y[I % 6], 7.f));
        Result.Add(Anchor);
    }
    return Result;
}

TArray<FOutpostAnchor> UOutpostLayoutLibrary::GetEquipmentAnchors()
{
    auto Anchors = GetWorkshopAnchors();
    for (int32 Index = 0; Index < Anchors.Num(); ++Index)
        Anchors[Index].LocalTransform.SetRotation(FRotator(0., Index < 6 ? -90. : 90., 0.).Quaternion());
    return Anchors;
}

FTransform UOutpostLayoutLibrary::ToWorld(const FOutpostAnchor& Anchor, const FTransform& Deck)
{
    return Anchor.LocalTransform * Deck;
}

TArray<FFGClearanceData> UOutpostLayoutLibrary::GetBuildingClearance(bool Hub, const UOutpostProfile* Profile)
{
    TArray<FFGClearanceData> Data;
    const auto Enabled=[&](EOutpostFeature Feature){return !Profile || Profile->IsFeatureEnabled(Feature);};
    const auto Box=[&](FVector Low,FVector High,double Yaw=0.,FVector Offset=FVector::ZeroVector)
    {
        FFGClearanceData Row;
        Row.Type=EClearanceType::CT_Default;
        Row.ClearanceBox=FBox(Low,High);
        Row.RelativeTransform=FTransform(FRotator(0,Yaw,0),Offset+FVector(0,0,190.));
        Data.Add(Row);
    };
    if (Hub)
    {
        Box(FVector(-1600,-1600,-190),FVector(1600,1600,600));
        Box(FVector(1600,-1240,0),FVector(2650,1240,1100));
        for (double Yaw:{120.,-120.}) Box(FVector(1250,-1010,-190),FVector(4300,1010,600),Yaw);
        for (double Yaw:{40.,-40.,80.,-80.}) Box(FVector(1570,-440,-190),FVector(4350,440,600),Yaw);
        for (double Y:{-580.,580.}) Box(FVector(2640,Y-367,0),FVector(3491,Y+367,530));
        if(Enabled(EOutpostFeature::MilestoneShip))
        {
            Box(FVector(3180,-665,-190),FVector(4640,665,1100),60.);
            Box(FVector(3620,-900,1100),FVector(6100,900,3300),60.);
        }
    }
    else
    {
        Box(FVector(-1550,-1550,-100),FVector(1550,1550,500));
        Box(FVector(-600,-600,0),FVector(600,600,28000));
        for (double Yaw:{40.,-40.,80.,-80.}) Box(FVector(1350,-250,-190),FVector(4150,250,600),Yaw);
        Box(FVector(-3820,-260,-190),FVector(-1300,260,250));
        Box(FVector(-3620,-850,-30),FVector(-2990,0,300));
        const auto Anchors = GetConveyorAnchors(100.f);
        bool Used[2] = {};
        for (int32 Index=0; Index<Anchors.Num(); ++Index)
        {
            const auto& Anchor = Anchors[Index];
            if (Profile && !Profile->IsInputEnabled(Anchor.Id)) continue;
            Used[Index/3] = true;
            // End solid clearance at the snap plane to leave the belt approach free.
            Box(FVector(0,-140,-100),FVector(300,140,125),0.,Anchor.LocalTransform.GetLocation());
        }
        for (int32 Bank=0; Bank<2; ++Bank)
        {
            if (!Used[Bank]) continue;
            const double Side = Bank ? 1. : -1.;
            Box(FVector(-4358,-665,-190),FVector(-3940,665,334),0.,FVector(0,Side*1150,0));
            Box(FVector(-3940,-28,-76),FVector(-3292,28,-20),0.,FVector(0,Side*1150,0));
            Box(FVector(-3348,-513,-76),FVector(-3292,513,-20),0.,FVector(0,Side*665,0));
        }
    }
    return Data;
}

bool UOutpostLayoutLibrary::FitPlatformToTerrain(AActor& Preview, const UOutpostProfile* Profile, bool AllowMove)
{
    constexpr double DeckHeight = 190.;
    constexpr double DeckClearance = 40.;
    constexpr double SupportLimit = 1800.;
    constexpr double SampleSpacing = 240.;
    auto* World = Preview.GetWorld();
    if (!World) return false;

    const FVector Origin = Preview.GetActorLocation();
    const FTransform Pose(FRotator(0., Preview.GetActorRotation().Yaw, 0.), Origin);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OutpostPlacementTerrain), false, &Preview);
    if (const auto* Hologram = Cast<AFGHologram>(&Preview))
        for (auto* Child : Hologram->GetHologramChildren()) Query.AddIgnoredActor(Child);

    double Height = Origin.Z;
    for (const auto& Area : GetBuildingClearance(true, Profile))
    {
        const FBox& Box = Area.ClearanceBox;
        // The ship approach occupies airspace above the deck.
        if (Box.Min.Z > 0.) continue;
        const int32 Columns = FMath::Max(1, FMath::CeilToInt((Box.Max.X - Box.Min.X) / SampleSpacing));
        const int32 Rows = FMath::Max(1, FMath::CeilToInt((Box.Max.Y - Box.Min.Y) / SampleSpacing));
        const FTransform AreaPose = Area.RelativeTransform * Pose;
        for (int32 Column = 0; Column <= Columns; ++Column)
            for (int32 Row = 0; Row <= Rows; ++Row)
            {
                const FVector Sample = AreaPose.TransformPosition(FVector(
                    FMath::Lerp(Box.Min.X, Box.Max.X, double(Column) / Columns),
                    FMath::Lerp(Box.Min.Y, Box.Max.Y, double(Row) / Rows), 0.));
                FHitResult Hit;
                if (!World->LineTraceSingleByChannel(Hit, Sample + FVector(0., 0., SupportLimit + 1200.),
                    Sample - FVector(0., 0., DeckHeight + SupportLimit), ECC_Visibility, Query)) continue;
                if (!Hit.GetComponent() || Hit.GetComponent()->Mobility != EComponentMobility::Static ||
                    Cast<AFGBuildable>(Hit.GetActor())) continue;
                if (Hit.bStartPenetrating) return false;
                Height = FMath::Max(Height, Hit.ImpactPoint.Z + DeckClearance - DeckHeight);
            }
    }
    if (Height - Origin.Z <= 1.) return true;
    if (!AllowMove || Height - Origin.Z > SupportLimit - 20.) return false;
    return Preview.SetActorLocation(FVector(Origin.X, Origin.Y, Height), false, nullptr, ETeleportType::TeleportPhysics);
}
