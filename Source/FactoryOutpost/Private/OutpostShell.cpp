#include "OutpostShell.h"
#include "OutpostGiftClearance.h"
#include "FGFallingGiftBundle.h"
#include "OutpostDeckGeometry.h"
#include "OutpostCarrierComponent.h"
#include "OutpostHullComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "GameFramework/Pawn.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

// RIF4 fa4fb468eabf, measured centimetres above the deck. Collision is never
// derived from the current rig pose on the game thread or the dedicated server.
TArray<FOutpostHullBox> FOutpostShell::Geometry(int32 Pose)
{
    TArray<FOutpostHullBox> Out;
    if (Pose<0 || Pose>8) return Out;
    const auto Arc=[&](double Inner,double Outer,double Low,double High,int32 Count,double Start=0.,double Span=360.)
    {
        const double Step=Span/Count;
        const double HalfWidth=Outer*FMath::Tan(FMath::DegreesToRadians(Step*.5))+.5;
        for (int32 I=0;I<Count;++I)
        {
            const double Angle=Start+(I+.5)*Step;
            const FVector Axis=FRotator(0.,Angle,0.).Vector();
            Out.Add({Axis*((Inner+Outer)*.5)+FVector(0,0,(Low+High)*.5),
                FVector((Outer-Inner)*.5,HalfWidth,(High-Low)*.5),Angle});
        }
    };
    const auto Cap=[&](double Radius,double Z)
    {
        // Eight intersecting chords closely follow the edge without a
        // square collision overhang on cardinal or diagonal approaches.
        for (int32 I=0;I<8;++I)
            Out.Add({FVector(0,0,Z-9.),FVector(.98*Radius,.196*Radius,9.),I*22.5});
    };
    if (!Pose) { Cap(501.,21.); return Out; }
    constexpr double Roof[]={21.,522.,722.,1022.,1622.,3422.,9599.,14800.,22336.};
    const double Drum=FMath::Min(Roof[Pose],3422.)-522.;
    double Base=4.;
    if (Pose>=5)
    {
        Arc(495.,551.,Base,124.,16);
        Arc(495.,686.,124.,1760.,16);
        Arc(495.,550.,1760.,1800.,16);
        Base=1800.;
    }
    if (Pose>=4) { Arc(495.,550.,Base,Base+600.,16); Base+=600.; }
    if (Pose>=3) { Arc(495.,540.,Base,Base+300.,16); Base+=300.; }
    if (Pose>=2) { Arc(495.,560.,Base,Base+200.,16); }
    Arc(493.,544.,FMath::Max(4.,Drum),Drum+504.,16);
    if (Pose<=5) { Cap(525.,Roof[Pose]-6.); return Out; }
    // Leave the optical bore accessible at both open endpoints.
    Arc(495.,1090.,3404.,Roof[6],20);
    if (Pose==6) return Out;
    // The return flange is narrow. The vessel itself is hollow to R~1100.
    Arc(495.,1110.,9600.,9690.,20);
    Arc(1092.,1120.,9690.,9930.,20);
    Arc(1092.,1230.,9930.,10400.,20);
    Arc(1092.,1430.,10400.,14300.,24);
    // Discrete pressure vessels, not another solid ring.
    for (const auto& V : {FVector(40,11600,12500),FVector(70,10650,13800),
        FVector(130,10800,13800),FVector(160,11100,13700),FVector(190,11050,13100),
        FVector(220,12350,13750),FVector(250,10500,13200),FVector(310,10800,13650),
        FVector(340,11100,12400)})
        Arc(1415.,1640.,V.Y,V.Z,2,V.X-11.,22.);
    Arc(1092.,1375.,14300.,14670.,20);
    Arc(495.,1380.,14670.,14800.,20);
    if (Pose==7) return Out;
    Arc(450.,1340.,14800.,16200.,20);
    Arc(450.,1530.,16200.,17740.,24);
    Cap(479.,17716.);
    Arc(665.,1540.,17740.,17980.,24);
    Arc(1425.,1530.,17980.,18035.,24);
    // Taper each end of the split crown. No blocker between the azimuths.
    for (double Offset:{0.,180.})
    {
        Arc(1150.,1460.,18035.,18600.,5,-86.+Offset,52.);
        Arc(1090.,1480.,18600.,19200.,5,-85.+Offset,50.);
        Arc(1020.,1370.,19200.,19800.,4,-82.+Offset,44.);
    }
    Arc(990.,1280.,19800.,20340.,3,106.,36.);
    Arc(955.,1410.,20340.,20670.,1,117.,7.);
    Arc(940.,1320.,19800.,20700.,4,-84.,40.);
    Arc(885.,1220.,20700.,21400.,4,-77.,34.);
    Arc(830.,1140.,21400.,22000.,3,-71.,22.);
    Arc(815.,935.,22000.,Roof[8],1,-62.,4.);
    return Out;
}

static bool CheckOutpostShell(AActor& Owner,int32 Pose,int32 Previous,FString& Reason,
    TArray<AFGFallingGiftBundle*>* Gifts)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_SettlementOverlap);
    const auto Deck=OutpostDeckFrame(Owner);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OutpostSettledShell),false,&Owner);
    TArray<FOverlapResult> Hits;
    const auto Check=[&](const FOutpostHullBox& Box,bool RidersOnly)
    {
        Hits.Reset();
        Owner.GetWorld()->OverlapMultiByObjectType(Hits,Deck.TransformPosition(Box.Centre),
            Deck.GetRotation()*FRotator(0.,Box.Yaw,0.).Quaternion(),FCollisionObjectQueryParams::AllObjects,
            FCollisionShape::MakeBox(Box.Half),Query);
        for (const auto& Hit:Hits)
        {
            auto* Other=Hit.GetActor();
            auto* C=Hit.GetComponent();
            if (!C || !Other || Other==&Owner || Other->IsActorBeingDestroyed()) continue;
            if (const auto* Hub=Cast<AFGBuildableTradingPost>(Other))
                if (UOutpostCarrierComponent::IsAlignedWithHub(&Owner,Hub)) continue;
            const bool Mobile=Other->IsA<APawn>() || C->GetCollisionObjectType()==ECC_Vehicle || C->IsSimulatingPhysics();
            // Only the solid bundle participates, never its parachute or effects.
            // Wait for the complete scan before considering any relocation.
            if (!Mobile && C->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block)
                if (auto* Gift=Cast<AFGFallingGiftBundle>(Other))
                {
                    if (!Gifts) { Reason=Gift->GetName(); return false; }
                    Gifts->AddUnique(Gift);
                    continue;
                }
            if (!Mobile && (RidersOnly || (C->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block
                && !Other->IsA<AFGBuildable>()))) continue;
            Reason=Other->GetName();
            return false;
        }
        return true;
    };
    const auto Proposed=FOutpostShell::Geometry(Pose);
    const auto Installed=FOutpostShell::Geometry(Previous);
    const auto Contains=[](const TArray<FOutpostHullBox>& Shapes,const FOutpostHullBox& Box)
    {
        return Shapes.ContainsByPredicate([&](const auto& B)
        {return B.Centre==Box.Centre && B.Half==Box.Half && B.Yaw==Box.Yaw;});
    };
    // No new obstruction is created by identical installed boxes. Use an
    // enclosing query only to skip empty upper airspace. A broad hit alone
    // must never prevent settlement in a bore, around a fin or below a ledge.
    TOptional<bool> UpperOccupied;
    for (const auto& Box:Proposed)
    {
        if (Contains(Installed,Box)) continue;
        if (Box.Centre.Z-Box.Half.Z>=3404.)
        {
            if (!UpperOccupied.IsSet())
                UpperOccupied=Owner.GetWorld()->OverlapAnyTestByObjectType(
                    Deck.TransformPosition(FVector(0.,0.,12870.)),Deck.GetRotation(),FCollisionObjectQueryParams::AllObjects,
                    FCollisionShape::MakeBox(FVector(1800.,1800.,9467.)),Query);
            if (!UpperOccupied.GetValue()) continue;
        }
        if (!Check(Box,false)) return false;
    }
    // A thin wall overlap alone misses someone inside the well or on a lid
    // about to retract. Check the enclosed space and lost support separately.
    if (Pose>=1 && Pose<=5)
    {
        const double H=Proposed.Last().Centre.Z+9.;
        if (!Check({FVector(0,0,H*.5),FVector(490.,490.,H*.5),0.},true)) return false;
    }
    if (Previous>=0 && Previous!=Pose)
        for (auto Box:Installed)
        {
            if (Contains(Proposed,Box)) continue;
            Box.Centre.Z+=Box.Half.Z+4.;
            Box.Half.Z=5.;
            if (!Check(Box,true)) return false;
        }
    return true;
}

bool FOutpostShell::Clear(AActor& Owner,int32 Pose,int32 Previous,FString& Reason,bool bCommit)
{
    TArray<AFGFallingGiftBundle*> Gifts;
    if (!CheckOutpostShell(Owner,Pose,Previous,Reason,&Gifts)) return false;
    if (Gifts.IsEmpty()) return true;
    if (!OutpostGifts::Clear(Owner,OutpostDeckFrame(Owner),Gifts,bCommit,Reason)) return false;
    // Collision registration and overlap callbacks can change occupancy.
    return !bCommit || CheckOutpostShell(Owner,Pose,Previous,Reason,nullptr);
}

bool OutpostSettle(AActor& Owner,FOutpostSettlement& State,int32 Target)
{
    if (!Owner.HasAuthority() || Target<0 || Target>8 || Owner.IsActorBeingDestroyed()) return false;
    if (State.Installed==Target && State.Pending==INDEX_NONE) return false;
    FString Reason;
    if (State.Installed!=Target && !FOutpostShell::Clear(Owner,Target,State.Installed,Reason,true))
    {
        if (State.Pending==Target && State.Obstruction==Reason) return false;
        State.Pending=Target;
        State.Obstruction=Reason;
        UE_LOG(LogTemp,Warning,TEXT("Outpost %s pose %d waiting for %s to clear."),*Owner.GetName(),Target,*Reason);
    }
    else
    {
        State.Installed=Target;
        State.Pending=INDEX_NONE;
        State.Obstruction.Reset();
    }
    ++State.Revision;
    Owner.FlushNetDormancy();
    Owner.ForceNetUpdate();
    return true;
}

void UOutpostHullComponent::Initialize(const TArray<FOutpostHullBox>& Boxes)
{
    Setup=NewObject<UBodySetup>(this,NAME_None,RF_Transient);
    Setup->bNeverNeedsCookedCollisionData=true;
    Setup->CollisionTraceFlag=CTF_UseSimpleAsComplex;
    Setup->AggGeom.BoxElems.Reserve(Boxes.Num());
    for (const auto& Box:Boxes)
    {
        auto& Shape=Setup->AggGeom.BoxElems.AddDefaulted_GetRef();
        Shape.X=Box.Half.X*2.;
        Shape.Y=Box.Half.Y*2.;
        Shape.Z=Box.Half.Z*2.;
        Shape.Rotation=FRotator(0.,Box.Yaw,0.);
        Shape.Center=Box.Centre;
        BoxBounds+=FBox::BuildAABB(FVector::ZeroVector,Box.Half).TransformBy(
            FTransform(Shape.Rotation,Box.Centre));
    }
}
UBodySetup* UOutpostHullComponent::GetBodySetup() { return Setup.Get(); }
FBoxSphereBounds UOutpostHullComponent::CalcBounds(const FTransform& LocalToWorld) const
{
    return BoxBounds.IsValid?FBoxSphereBounds(BoxBounds).TransformBy(LocalToWorld):
        FBoxSphereBounds(LocalToWorld.GetLocation(),FVector::ZeroVector,0.);
}

void FOutpostShell::Sync(AActor& Owner,const FOutpostSettlement& Settlement)
{
    const int32 Pose=Settlement.Installed;
    if (LastNotice!=Settlement.Revision && Settlement.Pending!=INDEX_NONE)
    {
        auto* PC=Owner.GetWorld()->GetFirstPlayerController();
        if (PC && PC->IsLocalController() && PC->GetPawn() &&
            FVector::DistSquared(PC->GetPawn()->GetActorLocation(),Owner.GetActorLocation())<FMath::Square(24000.))
        {
            PC->ClientMessage(FString::Printf(TEXT("Rift %d waiting for clearance (%s). Stay off the moving assembly."),
                Settlement.Pending,*Settlement.Obstruction));
            LastNotice=Settlement.Revision;
        }
    }
    // At a blocked end stop the rig has already reached its final frame.
    // Show the physical support left under a rider until they step clear.
    // This is a local visual only, keyed by the two settled IDs.
    if (Owner.GetNetMode()!=NM_DedicatedServer && (MarkedPending!=Settlement.Pending || Built!=Pose))
    {
        if (RetainedSurfaces.IsValid()) RetainedSurfaces->DestroyComponent();
        RetainedSurfaces.Reset();
        MarkedPending=Settlement.Pending;
        if (MarkedPending>=0 && Pose>=0 && Pose!=MarkedPending)
            if (auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")))
            {
                const auto TargetBoxes=Geometry(MarkedPending);
                auto* Support=NewObject<UInstancedStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
                Owner.AddInstanceComponent(Support);
                Support->SetupAttachment(Owner.GetRootComponent());
                Support->ComponentTags.Add(TEXT("FactoryOutpost.Physical"));
                Support->SetMobility(EComponentMobility::Movable);
                Support->SetWorldTransform(OutpostDeckFrame(Owner));
                Support->SetStaticMesh(Cube);
                if (auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/FactoryOutpost/Works/M_OutpostPaint.M_OutpostPaint")))
                    Support->SetMaterial(0,Paint);
                Support->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Support->SetGenerateOverlapEvents(false);
                Support->SetCanEverAffectNavigation(false);
                Support->SetCastShadow(false);
                for (const auto& Old:Geometry(Pose))
                    if (!TargetBoxes.ContainsByPredicate([&](const auto& B){
                        return B.Centre==Old.Centre && B.Half==Old.Half && B.Yaw==Old.Yaw;
                    })) Support->AddInstance(FTransform(FRotator(0,Old.Yaw,0),Old.Centre,Old.Half/50.));
                Support->RegisterComponent();
                RetainedSurfaces=Support;
            }
    }
    if (Pose==INDEX_NONE && Built!=INDEX_NONE) Retire();
    if (Built==Pose || Pose<0 || Pose>8) return;
    TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_InstallShell);
    const auto Target=Geometry(Pose);
    const auto Old=Geometry(Built);
    // At most four stationary broadphase bodies. Group by height so a
    // crown extension never re-registers the walkable ground shapes.
    int32 Retained=0;
    for (int32 Bank=0;Bank<4;++Bank)
    {
        const auto Matches=[Bank](const FOutpostHullBox& Box)
        {
            const double Low=Box.Centre.Z-Box.Half.Z;
            return Bank==(Low>=14800.?3:Low>=9600.?2:Low>=3404.?1:0);
        };
        const auto NewBoxes=Target.FilterByPredicate(Matches);
        if (Bodies[Bank].IsValid())
        {
            const auto OldBoxes=Old.FilterByPredicate(Matches);
            bool Same=OldBoxes.Num()==NewBoxes.Num();
            for (int32 I=0;Same && I<OldBoxes.Num();++I)
                Same=OldBoxes[I].Centre==NewBoxes[I].Centre && OldBoxes[I].Half==NewBoxes[I].Half && OldBoxes[I].Yaw==NewBoxes[I].Yaw;
            if (Same) { Retained+=NewBoxes.Num(); continue; }
        }
        UOutpostHullComponent* Part=nullptr;
        if (!NewBoxes.IsEmpty())
        {
            Part=NewObject<UOutpostHullComponent>(&Owner,NAME_None,RF_Transient);
            Owner.AddInstanceComponent(Part);
            Part->SetupAttachment(Owner.GetRootComponent());
            Part->SetMobility(EComponentMobility::Movable);
            Part->Initialize(NewBoxes);
            Part->SetWorldTransform(OutpostDeckFrame(Owner));
            Part->ComponentTags.Add(TEXT("FactoryOutpost.Settled"));
            Part->SetCollisionProfileName(TEXT("BlockAll"));
            Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Part->SetCollisionResponseToChannel(ECC_GameTraceChannel13,ECR_Ignore);
            Part->SetGenerateOverlapEvents(false);
            Part->SetCanEverAffectNavigation(Bank==0);
        }
        if (auto* Previous=Bodies[Bank].Get()) Previous->DestroyComponent();
        Bodies[Bank]=Part;
        if (Part) Part->RegisterComponent();
    }
    Built=Pose;
    UE_LOG(LogTemp,Display,TEXT("Outpost %s installed pose %d with %d simple shapes (%d retained)."),
        *Owner.GetName(),Pose,Target.Num(),Retained);
}
void FOutpostShell::Retire()
{
    if (RetainedSurfaces.IsValid()) RetainedSurfaces->DestroyComponent();
    RetainedSurfaces.Reset();
    MarkedPending=INDEX_NONE;
    for (auto& Body:Bodies)
    {
        if (Body.IsValid()) Body->DestroyComponent();
        Body.Reset();
    }
    Built=INDEX_NONE;
}
