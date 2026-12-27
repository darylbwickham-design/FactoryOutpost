#include "OutpostCampaignFoundation.h"
#include "FGActorRepresentation.h"
#include "FGActorRepresentationManager.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UnrealType.h"

void AOutpostCampaignFoundation::SetCampaignMarker(UWorld* World,const FVector& Location,bool Remove)
{
 struct FPin { TWeakObjectPtr<UFGActorRepresentation> Home; bool Owned=false; };
 static TMap<TWeakObjectPtr<AFGActorRepresentationManager>,FPin> Pins;
 auto* Manager=AFGActorRepresentationManager::Get(World);
 if(!Manager)return;
 for(auto It=Pins.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
 auto& Pin=Pins.FindOrAdd(Manager);
 auto& Home=Pin.Home;
 auto& OwnsMarker=Pin.Owned;
 if(Remove){
  if(OwnsMarker&&Home.IsValid()&&!Home->GetRealActor())
   Manager->RemoveRepresentation(Home.Get());
  Home.Reset();
  OwnsMarker=false;
  return;
 }
 if(Home.IsValid()&&FVector::DistSquared(Home->GetActorLocation(),Location)<10000.)return;
 if(Home.IsValid()&&OwnsMarker&&!Home->GetRealActor())Manager->RemoveRepresentation(Home.Get());
 Home.Reset();
 OwnsMarker=false;

 // Build_TradingPost assigns both the map texture and a separate masked UI
 // material. The no-actor factory only takes the texture. Install the material
 // before registration, when the compass creates its dynamic material.
 auto* Icon=LoadObject<UTexture2D>(nullptr,TEXT("/Game/FactoryGame/Interface/UI/Assets/Map/MapCompass_Icon_hub.MapCompass_Icon_hub"));
 auto* Face=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/FactoryGame/Interface/UI/Minimap/IconMaterials/MI_CompassIcon_Hub.MI_CompassIcon_Hub"));
 auto* MaterialField=FindFProperty<FObjectPropertyBase>(UFGActorRepresentation::StaticClass(),TEXT("mRepresentationCompassMaterial"));
 if(!Icon||!Face||!MaterialField){
  UE_LOG(LogTemp,Warning,TEXT("Outpost compass missing native resources: texture=%s material=%s field=%d"),
   *GetNameSafe(Icon),*GetNameSafe(Face),int(MaterialField!=nullptr));
  return;
 }
 TArray<UFGActorRepresentation*> Known;
 Manager->GetAllActorRepresentations(Known);
 for(auto* Rep:Known){
  if(!IsValid(Rep)||Rep->GetRepresentationType()!=ERepresentationType::RT_Hub||
     FVector::DistSquared(Rep->GetActorLocation(),Location)>=10000.)continue;
  if(Rep->GetRealActor()||Rep->GetRepresentationCompassMaterial()==Face){
   Home=Rep;return;
  }
  // A matching localized label alone does not establish ownership.
 }
 auto* Mark=Manager->CreateNewRepresentationNoActor(Location,Icon,FLinearColor::White,0.f,true,true,ERepresentationType::RT_Hub);
 if(!Mark)return;
 MaterialField->SetObjectPropertyValue_InContainer(Mark,Face);
 if(auto* Label=FindFProperty<FTextProperty>(Mark->GetClass(),TEXT("mRepresentationText")))
  *Label->ContainerPtrToValuePtr<FText>(Mark)=NSLOCTEXT("FactoryOutpost","OutpostPin","Outpost");
 Manager->AddRepresentation(Mark);
 Mark->SetLocalCompassViewDistance(ECompassViewDistance::CVD_Always);
 Home=Mark;
 OwnsMarker=true;
 UE_LOG(LogTemp,Display,TEXT("Outpost compass texture=%s material=%s visible=%d"),
  *GetNameSafe(Mark->GetRepresentationTexture()),*GetNameSafe(Mark->GetRepresentationCompassMaterial()),int(Mark->GetShouldShowInCompass()));
}
