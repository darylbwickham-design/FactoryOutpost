#pragma once
#include "CoreMinimal.h"

// Above-ground additions shared by the hologram and preview.
// Coordinates are in centimetres in each wing's local frame.
namespace OutpostSiteFootprint
{
 // Leave the lowest treads buried on level terrain. Existing save anchors remain absolute.
 inline constexpr double DeckRise=135.;
 struct FExtension{
  double Yaw,Start,End,Lateral,HalfWidth,Top;
  FVector Axis()const{return FRotator(0.,Yaw,0.).Vector();}
  bool Overlaps(const FVector& Mid,const FVector& Half)const{
   const FVector Forward=Axis(),Across(-Forward.Y,Forward.X,0.);
   const FVector D=Mid-Forward*((Start+End)*.5)-Across*Lateral;
   const double Length=(End-Start)*.5;
   const FVector Ax=Forward.GetAbs(),Ay=Across.GetAbs(),Limit=Half+Ax*Length+Ay*HalfWidth;
   return Mid.Z-Half.Z<Top&&FMath::Abs(D.X)<Limit.X&&FMath::Abs(D.Y)<Limit.Y&&
    FMath::Abs(D|Forward)<Length+(Half|Ax)&&FMath::Abs(D|Across)<HalfWidth+(Half|Ay);
  }
 };
 inline constexpr FExtension Extensions[]={
  {120.,1250.,4300.,0.,1010.,600.},{-120.,1250.,4300.,0.,1010.,600.},
  {0.,2640.,3491.,-580.,367.,530.},{0.,2640.,3491.,580.,367.,530.},
  {40.,1570.,4350.,0.,440.,600.},{-40.,1570.,4350.,0.,440.,600.},
  {80.,1570.,4350.,0.,440.,600.},{-80.,1570.,4350.,0.,440.,600.}
 };
}
