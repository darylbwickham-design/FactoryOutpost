#include "OutpostDeckGeometry.h"
#include "Buildables/FGBuildableFoundation.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "FGLadderComponent.h"
#include "Hologram/FGHologram.h"

namespace
{
struct FEntrance
{
    double Edge, HalfWidth, Top;
};
// Last authored tread, deck cm. Keep the two approaches inside the belt gap.
constexpr FEntrance Entrances[] = {{2968.,228.,-167.},{-3940.,256.,-188.}};
bool IsLanding(const UPrimitiveComponent* Part)
{
    if (!Part) return false;
    const auto* Actor = Part->GetOwner();
    if (Cast<AFGBuildableFoundation>(Actor)) return true;
    return Actor && !Actor->IsA<AFGBuildable>() && Part->Mobility == EComponentMobility::Static
        && Part->GetCollisionObjectType() == ECC_WorldStatic;
}
}

bool OutpostEntrances(const AActor& Owner, const FTransform& Deck, TArray<FOutpostDeckPart>* Parts)
{
    auto* World=Owner.GetWorld();
    if (!World) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OutpostLanding),false,&Owner);
    if (const auto* Ghost=Cast<AFGHologram>(&Owner))
        for (auto* Child:Ghost->GetHologramChildren()) Query.AddIgnoredActor(Child);
    bool Fits=true;
    for (const auto& End:Entrances)
    {
        const double Sign=End.Edge>0.?1.:-1.;
        double Floor=End.Top;
        TSet<const UPrimitiveComponent*> Supports;
        const auto Sample=[&](double Run)
        {
            double Low=End.Top;
            for (double Y:{-End.HalfWidth+12.,0.,End.HalfWidth-12.})
            {
                const FVector P=Deck.TransformPosition(FVector(End.Edge+Sign*Run,Y,0.));
                FHitResult Hit;
                if (!World->LineTraceSingleByChannel(Hit,P+FVector(0,0,12),P-FVector(0,0,2000),ECC_Visibility,Query)
                    || !IsLanding(Hit.GetComponent()) || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.55)
                {
                    Fits=false;
                    continue;
                }
                Supports.Add(Hit.GetComponent());
                Low=FMath::Min(Low,Hit.ImpactPoint.Z-P.Z-8.);
            }
            return Low;
        };
        int32 Index=0;
        const auto Add=[&](double Run,double Side,double Z,double Length,double Width,double Height,int32 Kind)
        {
            if (!Parts) return;
            auto& Piece=Parts->AddDefaulted_GetRef();
            Piece.Id=FName(*FString::Printf(TEXT("entrance.%s.%d"),Sign>0.?TEXT("front"):TEXT("rear"),Index++));
            Piece.Kind=Kind;
            Piece.Asset=TEXT("/Engine/BasicShapes/Cube.Cube");
            Piece.Local=FTransform(FRotator(0.,Sign>0.?0.:180.,0.),FVector(End.Edge+Sign*Run,Side,Z),
                FVector(Length,Width,Height)/100.);
        };
        double Run=0., Top=End.Top;
        // Continue the original short stair. On high stilts use a native climb volume
        // and steel ladder instead of running a ramp through the conveyor approach.
        do
        {
            Floor=Sample(Run+18.);
            Top-=17.;
            Add(Run+17.,0.,Top-9.,34.4,End.HalfWidth*2.,18.,10);
            Run+=34.;
        } while (Floor<Top-18. && Run<136.);
        if (Floor<Top-18.)
        {
            Floor=FMath::Min(Floor,Sample(Run+10.));
            const double Height=Top-Floor;
            for (double Y:{-81.,81.}) Add(Run+6.,Y,Top-Height*.5,12.,12.,Height,10);
            const int32 Count=FMath::Max(1,FMath::CeilToInt(Height/28.));
            for (int32 I=0;I<Count;++I) Add(Run+7.,0.,Top-(I+.5)*Height/Count,10.,152.,6.,10);
            Add(Run+52.,0.,Top-Height*.5+36.,86.,144.,Height+72.,11);
        }
        if (Parts) continue;
        // Validate the authored bottom course and extensions separately. Only the
        // particular supporting terrain/foundation components can penetrate them.
        const auto Clear=[&](double A,double B,double Width,double Bottom,double High)
        {
            TArray<FOverlapResult> Hits;
            const FVector Centre(End.Edge+Sign*(A+B)*.5,0.,(Bottom+High)*.5);
            World->OverlapMultiByObjectType(Hits,Deck.TransformPosition(Centre),Deck.GetRotation(),
                FCollisionObjectQueryParams::AllObjects,FCollisionShape::MakeBox(FVector((B-A)*.5,Width,(High-Bottom)*.5)),Query);
            for (const auto& Hit:Hits)
            {
                const auto* C=Hit.GetComponent();
                if (!C || Supports.Contains(C) || C->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block) continue;
                if (C->GetCollisionEnabled()!=ECollisionEnabled::NoCollision) return false;
            }
            return true;
        };
        Fits &= Clear(-34.,Run,End.HalfWidth,Top-18.,End.Top+1.);
        if (Floor<Top-18.) Fits &= Clear(Run,Run+96.,88.,Floor,Top+72.);
    }
    return Fits;
}

void OutpostRegisterLadder(AActor& Owner,const FTransform& Deck,const FOutpostDeckPart& Part)
{
    auto* Ladder=NewObject<UFGLadderComponent>(&Owner,NAME_None,RF_Transient);
    Owner.AddInstanceComponent(Ladder);
    Ladder->SetupAttachment(Owner.GetRootComponent());
    FTransform World=Part.Local*Deck;
    Ladder->SetBoxExtent(Part.Local.GetScale3D()*50.);
    World.SetScale3D(FVector::OneVector);
    Ladder->SetWorldTransform(World);
    Ladder->SetCanEverAffectNavigation(false);
    Ladder->ComponentTags.Add(TEXT("FactoryOutpost.Entrance"));
    Ladder->RegisterComponent();
    Ladder->mWallDirection=-World.GetUnitAxis(EAxis::X);
    Ladder->mClimbDirection=FVector::UpVector;
}
void OutpostRetireLadders(AActor& Owner)
{
    TInlineComponentArray<UFGLadderComponent*> Ladders(&Owner);
    for (auto* Ladder:Ladders)
        if (Ladder->ComponentHasTag(TEXT("FactoryOutpost.Entrance"))) Ladder->DestroyComponent();
}
