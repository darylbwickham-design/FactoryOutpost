#include "OutpostGiftClearance.h"
#include "OutpostWorldState.h"
#include "FGFallingGiftBundle.h"
#include "Buildables/FGBuildableFoundation.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/UnrealType.h"

namespace OutpostGifts
{
namespace
{
struct FLanding
{
    TWeakObjectPtr<AFGFallingGiftBundle> Gift;
    FVector From, To;
    FBox Reserve;
};

bool Landed(const AFGFallingGiftBundle& Gift)
{
    // CL 588266 exposes no public landing getter. CanBePickedUp alone also
    // returns true in flight. Treat an unknown native layout as occupied.
    const auto Flag=[&Gift](const TCHAR* Name,bool Expected)
    {
        const auto* P=FindFProperty<FBoolProperty>(AFGFallingGiftBundle::StaticClass(),Name);
        return P && P->GetPropertyValue_InContainer(&Gift)==Expected;
    };
    return Flag(TEXT("mHasLanded"),true) && Flag(TEXT("mIsFalling"),false)
        && Flag(TEXT("mWasPickedUp"),false);
}

bool Mobile(const AActor* A,const UPrimitiveComponent* C)
{
    return A->IsA<APawn>() || C->GetCollisionObjectType()==ECC_Vehicle || C->IsSimulatingPhysics();
}

bool Occupied(UWorld& World,const FBox& Volume,const FCollisionQueryParams& Query,bool RidersOnly)
{
    TArray<FOverlapResult> Hits;
    World.OverlapMultiByObjectType(Hits,Volume.GetCenter(),FQuat::Identity,
        FCollisionObjectQueryParams::AllObjects,FCollisionShape::MakeBox(Volume.GetExtent()),Query);
    for (const auto& Hit:Hits)
    {
        const auto* A=Hit.GetActor();
        const auto* C=Hit.GetComponent();
        if (!A || !C || A->IsActorBeingDestroyed()) continue;
        if (Mobile(A,C) || (!RidersOnly && (A->IsA<AFGBuildable>() || A->IsA<AFGFallingGiftBundle>()
            || C->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block))) return true;
    }
    return false;
}

bool Plan(AActor& Owner,const FTransform& Deck,AFGFallingGiftBundle& Gift,TArray<FLanding>& Plans)
{
    if (!Gift.HasAuthority() || !Landed(Gift) || !Gift.GetRootComponent() || Gift.GetAttachParentActor()
        || !Gift.GetIsReplicated() || !Gift.IsReplicatingMovement()) return false;
    TArray<AActor*> Children;
    Gift.GetAttachedActors(Children);
    if (Children.Num()) return false;
    TInlineComponentArray<UPrimitiveComponent*> Parts(&Gift);
    for (const auto* C:Parts) if (C->IsSimulatingPhysics()) return false;

    FVector Centre,Half;
    Gift.GetActorBounds(true,Centre,Half);
    // Only the native pickup footprint. Never move an oversized custom bundle.
    if (Half.ContainsNaN() || Half.GetMin()<=0. || Half.GetMax()>160.) return false;
    UWorld& World=*Owner.GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OutpostGiftLanding),false,&Gift);
    FBox Source=FBox::BuildAABB(Centre,Half+FVector(5.));
    Source.Max.Z+=32.;
    if (Occupied(World,Source,Query,true)) return false;

    // Keep the whole pickup and its approach clear of the largest Rift (R~1650)
    // and off the two ladder axes. Use real, nearly level walkable support.
    const FVector Padding(Half.X+60.,Half.Y+60.,FMath::Max(110.,Half.Z+10.));
    for (double Radius:{2250.,2750.,3550.,4450.})
    for (int32 I=0;I<12;++I)
    {
        const FVector Point=Deck.TransformPosition(FRotator(0.,15.+30.*I,0.).Vector()*Radius);
        double High=-BIG_NUMBER,Low=BIG_NUMBER;
        const auto Support=[&](double X,double Y)
        {
            FHitResult Hit;
            if (!World.LineTraceSingleByChannel(Hit,Point+FVector(X,Y,110.),Point+FVector(X,Y,-650.),ECC_Pawn,Query)
                || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.96) return false;
            const auto* A=Hit.GetActor();
            const auto* C=Hit.GetComponent();
            if (!A || !C) return false;
            if (A!=&Owner && !A->IsA<AFGBuildableFoundation>() && (A->IsA<AFGBuildable>()
                || C->Mobility!=EComponentMobility::Static || C->GetCollisionObjectType()!=ECC_WorldStatic)) return false;
            High=FMath::Max(High,Hit.ImpactPoint.Z);
            Low=FMath::Min(Low,Hit.ImpactPoint.Z);
            return High-Low<=6.;
        };
        if (!Support(0.,0.) || !Support(-Half.X,-Half.Y) || !Support(-Half.X,Half.Y)
            || !Support(Half.X,-Half.Y) || !Support(Half.X,Half.Y)) continue;
        const FBox Reserve=FBox::BuildAABB(FVector(Point.X,Point.Y,High+2.+Padding.Z),Padding);
        if (Plans.ContainsByPredicate([&](const FLanding& P){return P.Reserve.Intersect(Reserve);})
            || Occupied(World,Reserve,Query,false)) continue;
        const FVector From=Gift.GetActorLocation();
        const FVector To=From-Centre+FVector(Point.X,Point.Y,High+2.+Half.Z);
        Plans.Add({&Gift,From,To,Reserve});
        return true;
    }
    return false;
}

// Landing makes the bundle static. Preserve the exact component settings,
// actor identity, native save record, random reward and pickup lifecycle.
bool Move(AFGFallingGiftBundle& Gift,const FVector& Target)
{
    if (Gift.GetActorLocation().Equals(Target,.1)) return true;
    TInlineComponentArray<USceneComponent*> Parts(&Gift);
    TArray<EComponentMobility::Type,TInlineAllocator<8>> Before;
    for (const auto* C:Parts) Before.Add(C->Mobility);
    for (auto* C:Parts)
        if (C->Mobility!=EComponentMobility::Movable) C->SetMobility(EComponentMobility::Movable);
    Gift.SetActorLocation(Target,false,nullptr,ETeleportType::TeleportPhysics);
    for (int32 I=0;I<Parts.Num();++I)
        if (IsValid(Parts[I]) && Parts[I]->Mobility!=Before[I]) Parts[I]->SetMobility(Before[I]);
    return IsValid(&Gift) && Gift.GetActorLocation().Equals(Target,.1);
}
}

bool Clear(AActor& Owner,const FTransform& Deck,TArray<AFGFallingGiftBundle*>& Gifts,bool bCommit,FString& Reason)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_GiftClearance);
    if (Gifts.IsEmpty()) return true;
    auto* State=AOutpostWorldState::Get(&Owner);
    TArray<FLanding> Plans;
    Gifts.Sort([](const AFGFallingGiftBundle& A,const AFGFallingGiftBundle& B){return A.GetFName().LexicalLess(B.GetFName());});
    for (auto* Gift:Gifts)
    {
        Reason=Gift->GetName();
        if (!Owner.HasAuthority() || !State || !State->HasAuthority() || !Plan(Owner,Deck,*Gift,Plans)) return false;
    }
    if (bCommit) for (const auto& P:Plans)
    {
        auto* Gift=P.Gift.Get();
        if (!Gift) return false;
        Reason=Gift->GetName();
        if (!Gift->GetActorLocation().Equals(P.From,.1) || !Landed(*Gift)) return false;
        Gift->FlushNetDormancy();
        if (!Move(*Gift,P.To)) return false;
        Gift->ForceNetUpdate();
        if (Owner.GetNetMode()!=NM_Standalone) State->MulticastLandedGift(Gift,P.To);
        UE_LOG(LogTemp,Display,TEXT("Outpost %s moved landed gift %s to %s for Rift clearance."),
            *Owner.GetName(),*Reason,*P.To.ToString());
    }
    Reason.Reset();
    return true;
}
}

// Late joiners receive the native replicated transform. Already landed client
// meshes can be static when movement arrives, so repeat the same move locally.
void AOutpostWorldState::MulticastLandedGift_Implementation(AFGFallingGiftBundle* Gift,FVector Location)
{
    if (!HasAuthority() && IsValid(Gift) && Gift->GetWorld()==GetWorld() && !Gift->GetAttachParentActor())
        OutpostGifts::Move(*Gift,Location);
}
