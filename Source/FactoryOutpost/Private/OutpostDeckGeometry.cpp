#include "OutpostDeckGeometry.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Engine/World.h"
#include "EngineUtils.h"

FTransform OutpostDeckFrame(const AActor& Owner)
{
    return FTransform(FRotator(0., Owner.GetActorRotation().Yaw, 0.),
        Owner.GetActorLocation() + FVector(0, 0, 190.));
}

TArray<FOutpostDeckPart> OutpostDeckParts(const AActor& Owner, const FTransform& Deck, bool Hub, bool Docked)
{
    struct FPart { const TCHAR* Mesh; int32 Kind, Index; double X,Y,Z,QX,QY,QZ,QW,SX,SY,SZ; };
    static const FPart Parts[] = {
        #include "OutpostDeck.inl"
    };
    TArray<FOutpostDeckPart> Result;
    UWorld* World = Owner.GetWorld();
    if (!World) return Result;

    FCollisionQueryParams Query(SCENE_QUERY_STAT(OutpostDeckFeet), false, &Owner);
    if (!Hub && Docked)
        for (TActorIterator<AFGBuildableTradingPost> It(World); It; ++It)
            if (It->GetActorLocation().Equals(Owner.GetActorLocation(), 1.)) Query.AddIgnoredActor(*It);

    TMap<FIntPoint, double> FootHeights;
    for (const auto& Part : Parts)
    {
        if (Hub ? Part.Kind != 1 : Part.Kind != 5) continue;
        const FVector Anchor = Deck.TransformPosition(FVector(Part.X, Part.Y, 0.));
        const FVector Start = Anchor + FVector(0, 0, Hub ? 12. : 190.);
        FHitResult Hit;
        if (World->LineTraceSingleByChannel(Hit, Start, Anchor - FVector(0, 0, 50000.), ECC_Visibility, Query))
        {
            const double Heel = Hit.ImpactPoint.Z - Anchor.Z - (Hub ? 6. : 12.);
            FootHeights.Add(FIntPoint(Part.Kind, Part.Index), Hub ? Heel : FMath::Min(Heel, 120.));
        }
        else if (!Hub) FootHeights.Add(FIntPoint(Part.Kind, Part.Index), -67.);
    }

    for (int32 Row = 0; Row < UE_ARRAY_COUNT(Parts); ++Row)
    {
        const auto& Part = Parts[Row];
        const bool Included = Hub ? (Part.Kind <= 2 || Part.Kind == 4)
                                  : (Part.Kind >= 3 && Part.Kind <= 7 && Part.Kind != 4);
        if (!Included) continue;
        auto& Entry = Result.AddDefaulted_GetRef();
        Entry.Kind = Part.Kind;
        Entry.Index = Part.Index;
        Entry.Id = FName(*FString::Printf(TEXT("deck.%d"), Row));
        Entry.Asset = FString::Printf(TEXT("/FactoryOutpost/Works/%s.%s"), Part.Mesh, Part.Mesh);
        const FQuat Authored(Part.QX, Part.QY, Part.QZ, Part.QW);
        Entry.Local = FTransform(Part.Kind == 3 ? FQuat(FVector::UpVector, PI) * Authored : Authored,
            FVector(Part.X, Part.Y, Part.Z), FVector(Part.SX, Part.SY, Part.SZ));
        if (Part.Kind == 1 || Part.Kind == 2)
            if (const auto* Heel = FootHeights.Find(FIntPoint(1, Part.Index)))
            {
                if (Part.Kind == 2) Entry.Local.SetLocation(FVector(Part.X, Part.Y, *Heel));
                else Entry.Local.SetScale3D(FVector(Part.SX, Part.SY, FMath::Max(.015, (-58. - *Heel) / 100.)));
            }
        const double Ground = FootHeights.FindRef(FIntPoint(5, Part.Index));
        if (Part.Kind == 5) Entry.Local.AddToTranslation(FVector(0, 0, Ground));
        if (Part.Kind == 6) Entry.Local.SetScale3D(FVector(1, 1, FMath::Max(.015, (Part.Z - Ground - 25.) / 100.)));
    }
    if (Hub)
    {
        OutpostEntrances(Owner,Deck,&Result);
        int32 Serial=0;
        auto Add=[&](const TCHAR* Path,FVector P,FVector Scale,double Yaw,int32 Kind)
        {
            auto& E=Result.AddDefaulted_GetRef();
            E.Id=FName(*FString::Printf(TEXT("base.%d.%d"),Kind,Serial++));
            E.Kind=Kind;
            E.Asset=Path;
            E.Local=FTransform(FRotator(0,Yaw,0),P,Scale);
        };
        Add(TEXT("/FactoryOutpost/Models/SM_V22Underbody.SM_V22Underbody"), FVector::ZeroVector,
            FVector::OneVector, 0., 0);
        const FTransform Pad(FRotator(0.,150.,0.),FVector(2450.,4243.52448,680.));
        for (double X:{-362.,362.}) for (double Y:{738.,1250.})
        {
            FVector P=Pad.TransformPosition(FVector(X,Y,-883.));
            const FVector Start=Deck.TransformPosition(FVector(P.X,P.Y,12.));
            FHitResult Hit;
            if (!World->LineTraceSingleByChannel(Hit,Start,Start-FVector(0,0,50000),ECC_Visibility,Query)) continue;
            const double Stretch=Deck.TransformPosition(P).Z-Hit.ImpactPoint.Z+6.;
            if (Stretch<=0.) continue;
            Add(TEXT("/FactoryOutpost/Works/SM_R10_Jack_1af6e34fd.SM_R10_Jack_1af6e34fd"),P,FVector(1.75,1.75,Stretch/100.),150.,9);
            P.Z-=Stretch;
            Add(TEXT("/FactoryOutpost/Works/SM_R10_Shoe_02eea5631.SM_R10_Shoe_02eea5631"),P,FVector(1.6,1.6,1.),150.,9);
        }
    }
    return Result;
}
