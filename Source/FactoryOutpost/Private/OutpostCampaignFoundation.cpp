#include "OutpostCampaignFoundation.h"
#include "OutpostCampaignSite.h"
#include "OutpostProvider.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostMountHost.h"
#include "OutpostWorldState.h"
#include "OutpostSiteFootprint.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGFactoryColoringTypes.h"
#include "FGFactorySettings.h"
#include "FGPlayerStartTradingPost.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "FGPlayerController.h"
#include "UI/FGGameUI.h"
#include "UI/FGInteractWidget.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "FGBuildableSubsystem.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "OutpostWildlife.inl"
#include "OutpostCarrierComponent.h"

AOutpostCampaignFoundation::AOutpostCampaignFoundation()
{
 mAllowColoring=mShouldApplyCustomizationData=true;
 mDisplayName=NSLOCTEXT("FactoryOutpost","OutpostName","Outpost");
 mDescription=NSLOCTEXT("FactoryOutpost","OutpostHelp","Landing platform with a HUB terminal, two biomass burner bays, workshop docks and a Rift console.");
 auto* Model=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LandingDeck"));
 if(GetRootComponent())Model->SetupAttachment(GetRootComponent());
 else SetRootComponent(Model);
 SharedSite=CreateDefaultSubobject<UOutpostCampaignSite>(TEXT("CombinedOutpost"));
 ConstructorHelpers::FObjectFinder<UStaticMesh> Deck(UOutpostCampaignSite::DeckAsset());
 Model->SetStaticMesh(Deck.Object);
 Model->SetRelativeLocation(FVector(0,0,OutpostSiteFootprint::DeckRise+55.));
 Model->SetCollisionProfileName(TEXT("NoCollision"));
 LandingMesh=Model;
 DeckFrame=CreateDefaultSubobject<USceneComponent>(TEXT("AssemblyOrigin"));
 DeckFrame->SetupAttachment(GetRootComponent());
 DeckFrame->SetRelativeLocation(FVector(0,0,OutpostSiteFootprint::DeckRise+55.));
 // Only reserve the surface structures. The buried shaft never blocks placement.
 auto Region=[this](FVector Min,FVector Max){
  FFGClearanceData Bounds;
  Bounds.ClearanceBox=FBox(Min,Max+FVector(0,0,OutpostSiteFootprint::DeckRise));
  mClearanceData.Add(Bounds);
 };
 Region(FVector(-1620,-1620,1),FVector(1620,1620,580));
 Region(FVector(1620,-938,1),FVector(2980,938,860));
 for(const auto& E:OutpostSiteFootprint::Extensions){
  Region(FVector(E.Start,E.Lateral-E.HalfWidth,1),FVector(E.End,E.Lateral+E.HalfWidth,E.Top));
  mClearanceData.Last().RelativeTransform.SetRotation(FRotator(0.,E.Yaw,0.).Quaternion());
 }
 Region(FVector(-3537,-1849,1),FVector(-2301,1849,300));
 Region(FVector(-2301,-411,1),FVector(-1620,411,200));
}


void AOutpostCampaignFoundation::BeginPlay()
{
 Super::BeginPlay();
 UOutpostMountHost::AttachToSite(this);
 LandingMesh->SetVisibility(false,false);
 LandingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 // Native HUB starts take priority over the initial landing zone. Leave
 // explicit personal respawn points and blocked-start selection to the game.
 // Recreate these transient children on load and retire them with the deck.
 const auto* WorldRules=AOutpostWorldState::Get(this);
 const auto* Definition=UOutpostProviderLibrary::Active(this);
 const auto* Hardware=Definition&&Definition->Building?Definition->Building.Get():
     (WorldRules?WorldRules->GetBuildingProfile():nullptr);
 if(HasAuthority()&&(!Hardware||Hardware->IsFeatureEnabled(EOutpostFeature::Respawn))){
  for(double Y:{-360.,-120.,120.,360.}){
   auto* Berth=NewObject<UChildActorComponent>(this,NAME_None,RF_Transient);
   Berth->SetupAttachment(DeckFrame);
   Berth->SetRelativeLocationAndRotation(FVector(1810.,Y,132.),FRotator::ZeroRotator);
   Berth->SetChildActorClass(AFGPlayerStartTradingPost::StaticClass());
   Berth->RegisterComponent();
   }
 }
 // The pad meshes are decorative, and the deck below them uses simplified
 // collision. Recreate a flat Build Gun target on every load, including old saves.

 for(const auto& Slot:UOutpostLayoutLibrary::GetWorkshopAnchors()){
  if (Hardware && !Hardware->IsPadEnabled(Slot.Id)) continue;
  auto* Pad=NewObject<UBoxComponent>(this,NAME_None,RF_Transient);
  Pad->SetupAttachment(DeckFrame);
  Pad->SetRelativeLocation(Slot.LocalTransform.GetLocation()-FVector(0,0,3));
  Pad->SetBoxExtent(FVector(135.,135.,3.));
  Pad->SetCollisionProfileName(TEXT("BlockAll"));
  Pad->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  Pad->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
  Pad->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
  Pad->SetGenerateOverlapEvents(false);
  Pad->SetCanEverAffectNavigation(false);
  Pad->RegisterComponent();
 }

 if(HasAuthority()){
  RefreshWildlife();
  GetWorldTimerManager().SetTimer(WildlifeTimer,this,&AOutpostCampaignFoundation::RefreshWildlife,1.f,true);
 }
 ApplyCustomizationData_Native(GetCustomizationData_Native());
}

bool AOutpostCampaignFoundation::IsCoveredHatcher(const AFGCrabHatcher* Hatcher)
{
 if (!IsValid(Hatcher) || Hatcher->mCurrentHealth <= 0.f) return false;
 for (TActorIterator<AFGBuildableTradingPost> Hub(Hatcher->GetWorld()); Hub; ++Hub)
 {
  const auto* Carrier = Hub->FindComponentByClass<UOutpostCarrierComponent>();
  if (Carrier && !Carrier->IsBeingRemoved() && !Hub->GetIsDismantled() &&
      OutpostWildlife::UnderDeck(Carrier->GetDeckFrame().InverseTransformPosition(Hatcher->GetActorLocation())))
   return true;
 }
 for(TActorIterator<AOutpostCampaignFoundation> Site(Hatcher->GetWorld());Site;++Site){
  if(Site->SharedSite->IsRetired()||Site->IsActorBeingDestroyed())continue;
  if(OutpostWildlife::UnderDeck(Site->DeckFrame->GetComponentTransform().InverseTransformPosition(Hatcher->GetActorLocation())))
   return true;
 }
 return false;
}

void AOutpostCampaignFoundation::UpdateCoveredHatchers(UWorld* World)
{
 if (World && !World->bIsTearingDown) OutpostWildlife::Refresh(World);
}

void AOutpostCampaignFoundation::RefreshWildlife()
{
 UpdateCoveredHatchers(GetWorld());
}

void AOutpostCampaignFoundation::RetirePlatform()
{
 if(RetiringPlatform)return;
 RetiringPlatform=true;
 SharedSite->Pack();
 if (auto* State = AOutpostWorldState::Get(this)) State->RetireMountSite(this);
 auto* World=GetWorld();
 if(!World)return;
 GetWorldTimerManager().ClearTimer(WildlifeTimer);
 if(HasAuthority()){
  TArray<AFGBuildable*> Terminals;
  for(TActorIterator<AOutpostCampaignHubTerminal> It(World);It;++It)
   if(It->GetOwner()==this)Terminals.Add(*It);
  for(TActorIterator<AOutpostCampaignRiftTerminal> It(World);It;++It)
   if(It->GetOwner()==this)Terminals.Add(*It);
  for(auto* Terminal:Terminals)Terminal->Destroy();
  RefreshWildlife();
 }
}

void AOutpostCampaignFoundation::EndPlay(const EEndPlayReason::Type Reason)
{
 if (Reason==EEndPlayReason::Destroyed) RetirePlatform();
 else { GetWorldTimerManager().ClearTimer(WildlifeTimer); SharedSite->Pack(); }
 Super::EndPlay(Reason);
}

void AOutpostCampaignFoundation::PreSaveGame_Implementation(int32 SaveVersion,int32 GameVersion)
{
 Super::PreSaveGame_Implementation(SaveVersion,GameVersion);
 SharedSite->CaptureAnimationForSave();
}

void AOutpostCampaignFoundation::ApplyCustomizationData_Native(const FFactoryCustomizationData& Data)
{
 Super::ApplyCustomizationData_Native(Data);
 ApplyEnamel(SharedSite->Paint,Data);
 ApplyEnamel(SharedSite->RigPaint(),Data);
}

void AOutpostCampaignFoundation::ApplyEnamel(UMaterialInstanceDynamic* Paint,const FFactoryCustomizationData& S)
{
 if(!Paint)return;
 bool Original=S.Data.Num()<6;
 if(!Original&&S.ColorSlot==0){
  if(auto* Defaults=UFGFactorySettings::Get()){
   const auto& A=Defaults->mDefaultFactoryColor_Primary;
   const auto& B=Defaults->mDefaultFactoryColor_Secondary;
   const FLinearColor First(S.Data[0],S.Data[1],S.Data[2],A.A);
   const FLinearColor Second(S.Data[3],S.Data[4],S.Data[5],B.A);
   Original=First.Equals(A,.002f)&&Second.Equals(B,.002f);
  }
 }
 for(int32 I=0;I<6;++I)
  Paint->SetScalarParameterValue(FName(*FString::Printf(TEXT("Swatch%d"),I)),Original?-1.f:S.Data[I]);
}
const FOutpostAnchor* AOutpostCampaignFoundation::FindPad(const FVector& Local,double HalfSize,double Height)
{
 static const auto Slots=UOutpostLayoutLibrary::GetWorkshopAnchors();
 for(const auto& Slot:Slots){
  auto D=Local-Slot.LocalTransform.GetLocation();
  if(FMath::Abs(D.X)<=HalfSize&&FMath::Abs(D.Y)<=HalfSize&&FMath::Abs(D.Z)<=Height)return &Slot;
 }
 return nullptr;
}
const FOutpostAnchor* AOutpostCampaignFoundation::HitPad(const FHitResult& Hit,FTransform& Deck)
{
 auto* Foundation=Cast<AOutpostCampaignFoundation>(Hit.GetActor());
 if(!Foundation&&Hit.GetComponent())Foundation=Cast<AOutpostCampaignFoundation>(Hit.GetComponent()->GetOwner());
 if(!Foundation||!Foundation->DeckFrame||Foundation->IsActorBeingDestroyed())return nullptr;
 Deck=Foundation->DeckFrame->GetComponentTransform();
 const auto* Pad=FindPad(Deck.InverseTransformPosition(Hit.ImpactPoint),135.,18.);
 const auto* State=AOutpostWorldState::Get(Foundation);
 if(Pad && State && State->GetBuildingProfile() && !State->GetBuildingProfile()->IsPadEnabled(Pad->Id)) return nullptr;
 return Pad;
}
bool AOutpostCampaignFoundation::SnapWorkshop(AActor* Ghost,const FHitResult& Hit)
{
 FTransform Deck;
 const auto* R=HitPad(Hit,Deck);
 if(!R)return false;
 // Workshop fronts face local -Y. The central aisle is -X from row one, +X from row two.
 Ghost->SetActorLocationAndRotation(Deck.TransformPosition(R->LocalTransform.GetLocation()),
  Deck.TransformRotation(FRotator(0.,R->LocalTransform.GetLocation().X>-2900.?-90.:90.,0.).Quaternion()));
 return true;
}

int32 AOutpostCampaignFoundation::TargetTerminal(APlayerController* Player,const FTransform& Frame,bool RiftAvailable)
{
 if(!Player||!Player->GetPawn())return 0;
 auto* W=Player->GetWorld();
  FVector View;FRotator Facing;Player->GetPlayerViewPoint(View,Facing);
  const FVector Eye=Frame.InverseTransformPosition(View);
  const FVector WorldRay=Facing.Vector()*450.;
  const FVector Ray=Frame.InverseTransformVectorNoScale(WorldRay);
  auto Aiming=[&](const FVector& Centre,double Front){
   const FBox Screen=FBox::BuildAABB(Centre,FVector(86.,116.,104.));
   if((Eye.X-Centre.X)*Front<-12.||!FMath::LineBoxIntersection(Screen,Eye,Eye+Ray,Ray))return false;
   FHitResult Obstacle;
   if(!W->LineTraceSingleByChannel(Obstacle,View,View+WorldRay,ECC_Visibility,FCollisionQueryParams(NAME_None,false,Player->GetPawn())))return true;
   const auto Point=Frame.InverseTransformPosition(Obstacle.ImpactPoint);
   return Screen.ExpandBy(10.).IsInsideOrOn(Point)||FVector::DotProduct(Point-Centre,Ray)>=0.;
  };

 if(Aiming(FVector(2181,-356,198),-1.))return 1;
 if(RiftAvailable&&Aiming(FVector(-3379,-592,193),1.))return 2;
 return 0;
}

bool AOutpostCampaignFoundation::OpenTerminal(APlayerController* Controller,AFGBuildable* Owner,bool Hub)
{
 const auto* Player=Cast<AFGPlayerController>(Controller);
 auto* UI=Player?Player->GetGameUI():nullptr;
 if(!UI||UI->HasActiveInteractWidget()||!IsValid(Owner))return false;
 auto* Class=LoadClass<AFGBuildable>(nullptr,Hub?
  TEXT("/Game/FactoryGame/Buildable/Factory/HubTerminal/Build_HubTerminal.Build_HubTerminal_C"):
  TEXT("/Game/FactoryGame/Buildable/Factory/SpaceElevator/Build_SpaceElevator.Build_SpaceElevator_C"));
 auto* Ref=FindFProperty<FSoftClassProperty>(AFGBuildable::StaticClass(),TEXT("mInteractWidgetSoftClass"));
 if(!Class||!Ref)return false;
 auto* Widget=Cast<UClass>(Ref->ContainerPtrToValuePtr<FSoftObjectPtr>(Class->GetDefaultObject())->LoadSynchronous());
 if(!Widget&&Hub)Widget=LoadClass<UFGInteractWidget>(nullptr,TEXT("/Game/FactoryGame/Buildable/Factory/TradingPost/Widget_TradingPost.Widget_TradingPost_C"));
 if(!Widget||!Widget->IsChildOf(UFGInteractWidget::StaticClass())){
  UE_LOG(LogTemp,Warning,TEXT("No native terminal widget on %s"),*Class->GetName());return false;
 }

 if(!Owner)return false;
 Owner->SetActorEnableCollision(false);
 *Ref->ContainerPtrToValuePtr<FSoftObjectPtr>(Owner)=FSoftObjectPath(Widget);
 UI->OnToggleInteractWidget(Widget,Owner);
 UE_LOG(LogTemp,Display,TEXT("Outpost opened %s on %s"),*Widget->GetName(),*Owner->GetName());
 return true;
}

AFGBuildable* AOutpostCampaignFoundation::SpawnTerminal(UWorld* World,TSubclassOf<AFGBuildable> Class,
 const FTransform& Frame,bool Hub,AActor* Owner)
{
 if(!World||World->GetNetMode()==NM_Client||!Class)return nullptr;
 FActorSpawnParameters Params;
 Params.Owner=Owner;
 Params.ObjectFlags|=RF_Transient;
 Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 const FVector At=Frame.TransformPosition(Hub?FVector(2181,-356,208):FVector(-3379,-592,156));
 auto* Terminal=World->SpawnActor<AFGBuildable>(Class,At,Frame.Rotator(),Params);
 if(Terminal){
  Terminal->SetActorEnableCollision(false);
  Terminal->SetReplicates(true);
  Terminal->ForceNetUpdate();
 }
 return Terminal;
}
void AOutpostCampaignFoundation::InstallBurners(AActor* SiteOwner,const FTransform& SiteFrame,AFGBuildable* Hub,
 TArray<TObjectPtr<AFGBuildableGeneratorFuel>>& Saved,int32 Count)
{
 if(!IsValid(SiteOwner)||!SiteOwner->HasAuthority()||!IsValid(Hub))return;
 if(const auto* Rules=AOutpostWorldState::Get(SiteOwner))
  if(const auto* Profile=Rules->GetBuildingProfile();Profile&&!Profile->IsFeatureEnabled(EOutpostFeature::BiomassPower))return;
 if(Saved.Num()<Count)Saved.SetNum(Count);
 if(Saved.IsEmpty())return;
 auto* World=SiteOwner->GetWorld();
 for(int32 I=0;I<Saved.Num()&&I<2;++I){
  auto* Burner=Saved[I].Get();
  if(IsValid(Burner)&&Burner->GetParentBuildableActor()==Hub)continue;
  const int Side=I==0?-1:1;
  // The platform origin is 55 cm above Site. The pad adds another 10 cm.
  const FVector At=SiteFrame.TransformPosition(FVector(3100,580*Side,65));
  if(!IsValid(Burner)){
   auto* Factory=AFGBuildableSubsystem::Get(World);
   if(!Factory)continue;
   auto* Type=LoadClass<AFGBuildableGeneratorFuel>(nullptr,TEXT("/Game/FactoryGame/Buildable/Factory/GeneratorBiomass/Build_GeneratorIntegratedBiomass.Build_GeneratorIntegratedBiomass_C"));
   auto* Plan=LoadClass<UFGRecipe>(nullptr,TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_GeneratorIntegratedBiomass.Recipe_GeneratorIntegratedBiomass_C"));
   if(!Type||!Plan){
    UE_LOG(LogTemp,Error,TEXT("Outpost integrated generator unavailable"));
    return;
   }
   // Recover an existing unit at this exact socket if the save lacked the
   // reference. Never capture ordinary constructors or free-standing burners.
   Burner=nullptr;
   for(TActorIterator<AFGBuildableGeneratorFuel> It(World,Type);It;++It){
    if(It->GetClass()==Type&&It->GetActorLocation().Equals(At,1.)&&It->GetBuiltWithRecipe()==Plan){
     Burner=*It;break;
    }
   }
   if(!Burner){
    // Both roller intakes face the rear service aisle, clear of the cabin.
    const FTransform Pose(SiteFrame.TransformRotation(FRotator(0.,90.,0.).Quaternion()),At);
    Burner=Cast<AFGBuildableGeneratorFuel>(Factory->BeginSpawnBuildable(Type,Pose));
    if(!Burner)continue;
    Burner->SetBuiltWithRecipe(Plan);
    Burner->FinishSpawning(Pose);
   }
   if(!IsValid(Burner))continue;
   Saved[I]=Burner;
  }
  if(!Burner->HasActorBegunPlay())continue;
  Burner->SetParentBuildableActor(Hub);
  Burner->SetBuildableHiddenInGame(false);
  if(Burner->GetClass()->ImplementsInterface(UFGTradingPostIntegratedBuildable::StaticClass()))
   IFGTradingPostIntegratedBuildable::Execute_UpdateBuildableVisibility(Burner,true,true);
  auto* Plug=Burner->FindComponentByClass<UFGPowerConnectionComponent>();
  auto* Info=Burner->GetPowerInfo();
  if(Plug&&Info&&!Plug->GetPowerInfo())Plug->SetPowerInfo(Info);
  const int Links=Plug?Plug->GetMaxNumConnections():0;
  const bool Ready=Burner->GetFuelInventory()&&Info&&Links>0&&Plug->GetPowerInfo()==Info;
  UE_LOG(LogTemp,Display,TEXT("Outpost burner %d %s %.1f MW fuel=%d sockets=%d ready=%d"),
   I+1,*Burner->GetName(),Burner->GetDefaultPowerProductionCapacity(),Burner->GetFuelInventory()!=nullptr,Links,int(Ready));
 }
}

void AOutpostCampaignFoundation::IgnoreInstalledWorkshops(UWorld* World,TSubclassOf<AActor> Workshop,
 const FTransform& Deck,TSet<AActor*>& Ignored)
{
 if(!World||!Workshop)return;
 for(TActorIterator<AActor> It(World,Workshop);It;++It)
  if(FindPad(Deck.InverseTransformPosition(It->GetActorLocation()),1.,1.))Ignored.Add(*It);
}

AOutpostCampaignFoundation* AOutpostCampaignFoundation::FindWorkshopPlatform(UWorld* World,const FVector& Position)
{
 if(!World)return nullptr;
 for(TActorIterator<AOutpostCampaignFoundation> It(World);It;++It)
  if(!It->SharedSite->IsRetired()&&FindPad(It->DeckFrame->GetComponentTransform().InverseTransformPosition(Position),1.,1.))
   return *It;
 return nullptr;
}

AOutpostCampaignFoundation* AOutpostCampaignFoundation::RecoverFoundation(UWorld* World,
 TSubclassOf<AOutpostCampaignFoundation> Class,const FTransform& Anchor)
{
 if(!World||World->GetNetMode()==NM_Client||!Class)return nullptr;
 const FVector Position=Anchor.GetLocation()-FVector(0,0,OutpostSiteFootprint::DeckRise);
 for(TActorIterator<AOutpostCampaignFoundation> It(World,Class);It;++It)
  if(!It->SharedSite->IsRetired()&&It->GetActorLocation().Equals(Position,1.)&&It->GetActorQuat().Equals(Anchor.GetRotation(),.001))
   return *It;
 FActorSpawnParameters Params;
 Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 return World->SpawnActor<AOutpostCampaignFoundation>(Class,Position,Anchor.Rotator(),Params);
}

#include "FGClearanceData.h"
#include "Hologram/FGGenericBuildableHologram.h"

AOutpostPortableReceiver::AOutpostPortableReceiver()
{

 mHologramClass=AFGGenericBuildableHologram::StaticClass();
 mDisplayName=NSLOCTEXT("FactoryOutpost","PortableRift","Portable Rift");
 mDescription=NSLOCTEXT("FactoryOutpost","PortableHelp","Placement prototype. Transport is offline.");
 FFGClearanceData Volume;
 Volume.ClearanceBox=FBox(FVector(-200,-200,1),FVector(200,200,340));
 mClearanceData.Add(Volume);
 auto* Case=CreateDefaultSubobject<UBoxComponent>(TEXT("ReceiverCabinet"));
 Case->SetupAttachment(GetRootComponent());
 Case->SetBoxExtent(FVector(149,149,155));
 Case->SetRelativeLocation(FVector(0,0,155));
 Case->SetCollisionProfileName(TEXT("BlockAll"));

 auto* Part=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Receiver"));
 Part->SetupAttachment(GetRootComponent());
 ConstructorHelpers::FObjectFinder<UStaticMesh> Shell(TEXT("/FactoryOutpost/Works/SM_R10_Console_4c9feb20d.SM_R10_Console_4c9feb20d"));
 Part->SetStaticMesh(Shell.Object);
 Part->SetRelativeScale3D(FVector(.58));
 Part->SetCollisionProfileName(TEXT("NoCollision"));
}
