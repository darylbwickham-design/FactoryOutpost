#pragma once
#include "Creature/Enemy/FGCrabHatcher.h"
#include "OutpostSiteFootprint.h"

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
 struct FState{bool Hidden,Collision,Tick;};
 inline TMap<TWeakObjectPtr<AFGCrabHatcher>,FState> Covered;
 inline void Update(AFGCrabHatcher* H){
  if(!IsValid(H)||!H->HasAuthority())return;
  const TWeakObjectPtr<AFGCrabHatcher> Key(H);
  if(AOutpostCampaignFoundation::IsCoveredHatcher(H)){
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
  for(auto It=Covered.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
  for(TActorIterator<AFGCrabHatcher> It(World);It;++It)Update(*It);
 }
}
