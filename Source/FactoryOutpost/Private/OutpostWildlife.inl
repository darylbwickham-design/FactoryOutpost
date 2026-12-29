#pragma once
#include "Creature/Enemy/FGCrabHatcher.h"
#include "OutpostSiteFootprint.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace OutpostWildlife
{
 // Static hatchers cannot be relocated. Test against the rotated deck and
 // individual wings, leaving the open wedges and caves below them alone.
 inline bool UnderDeck(FVector P){
  if(P.Z < -460. || P.Z > 160.)return false;
  if(P.X*P.X+P.Y*P.Y<=1720.*1720.)return true;
  if(P.X>=1440.&&P.X<=2990.&&FMath::Abs(P.Y)<=1000.)return true;
  if(P.X>=-3630.&&P.X<=-2220.&&FMath::Abs(P.Y)<=1930.)return true;
  if(P.X>=-2380.&&P.X<=-1450.&&FMath::Abs(P.Y)<=490.)return true;
  for(const auto& Wing:OutpostSiteFootprint::Extensions){
   const FVector Axis=Wing.Axis();
   const double Along=P|Axis,Across=-P.X*Axis.Y+P.Y*Axis.X;
   if(Along>=Wing.Start-85.&&Along<=Wing.End+85.&&FMath::Abs(Across-Wing.Lateral)<=Wing.HalfWidth+85.)return true;
  }
  return false;
 }
 // Take a fresh snapshot per sweep. Dismantling the last deck still needs
 // an empty sweep to restore surviving hatchers to their original state.
 inline TArray<FTransform,TInlineAllocator<2>> DeckFrames(UWorld* World)
 {
  TArray<FTransform,TInlineAllocator<2>> Frames;
  for(TActorIterator<AFGBuildableTradingPost> Hub(World);Hub;++Hub)
  {
   const auto* Carrier=Hub->FindComponentByClass<UOutpostCarrierComponent>();
   if(Carrier && !Carrier->IsBeingRemoved() && !Hub->GetIsDismantled())
    Frames.Add(Carrier->GetDeckFrame());
  }
  for(TActorIterator<AOutpostCampaignFoundation> Site(World);Site;++Site)
  {
   if(!IsValid(Site->SharedSite) || !IsValid(Site->DeckFrame) ||
      Site->SharedSite->IsRetired() || Site->IsActorBeingDestroyed()) continue;
   Frames.Add(Site->DeckFrame->GetComponentTransform());
  }
  return Frames;
 }
 inline bool UnderAnyDeck(const AFGCrabHatcher& H,TConstArrayView<FTransform> Frames)
 {
  if(H.mCurrentHealth<=0.f)return false;
  const FVector Location=H.GetActorLocation();
  for(const auto& Frame:Frames)
   if(UnderDeck(Frame.InverseTransformPosition(Location)))return true;
  return false;
 }
 struct FState{bool Hidden,Collision,Tick;};
 inline TMap<TWeakObjectPtr<AFGCrabHatcher>,FState> Covered;
 inline void Update(AFGCrabHatcher* H,TConstArrayView<FTransform> Frames){
  if(!IsValid(H)||!H->HasAuthority())return;
  const TWeakObjectPtr<AFGCrabHatcher> Key(H);
  if(UnderAnyDeck(*H,Frames)){
   if(!Covered.Contains(Key)){
    Covered.Add(Key,FState{H->IsHidden(),H->GetActorEnableCollision(),H->IsActorTickEnabled()});
    H->FlushNetDormancy();
    UE_LOG(LogTemp,Verbose,TEXT("Outpost shielding hatcher %s"),*H->GetName());
   }
   if(!H->IsHidden())H->SetActorHiddenInGame(true);
   if(H->GetActorEnableCollision())H->SetActorEnableCollision(false);
   if(H->IsActorTickEnabled())H->SetActorTickEnabled(false);
  }else if(auto* Saved=Covered.Find(Key)){
   const FState State=*Saved;
   Covered.Remove(Key);
   H->FlushNetDormancy();
   // A death animation owns visibility and collision once health reaches zero.
   if (H->mCurrentHealth > 0.f)
   {
    H->SetActorHiddenInGame(State.Hidden);
    H->SetActorEnableCollision(State.Collision);
   }
   if (!H->IsActorBeingDestroyed()) H->SetActorTickEnabled(State.Tick);
  }
 }
 inline void Refresh(UWorld* World){
  if(!World||World->GetNetMode()==NM_Client)return;
  TRACE_CPUPROFILER_EVENT_SCOPE(Outpost_HatcherRefresh);
  for(auto It=Covered.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
  const auto Frames=DeckFrames(World);
  for(TActorIterator<AFGCrabHatcher> It(World);It;++It)Update(*It,Frames);
 }
}
