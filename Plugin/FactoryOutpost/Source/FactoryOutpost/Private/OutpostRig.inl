#pragma once
#include "ProceduralMeshComponent.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Interfaces/IPluginManager.h"
#include "UObject/StrongObjectPtr.h"
struct FLanceSample { float Frame,M[13]; };
struct FLancePath { TArray<FLanceSample> Keys; int32 Index=0; };
struct FLanceVertex {float X,Y,Z,NX,NY,NZ,Row,Tint;};
#include "Async/Async.h"
// Only ordinary arrays are populated on the worker. Registration, materials
// and the texture upload stay on the game thread.
struct FLancePrepared {
 TArray<FLancePath> Bodies;
 TMap<FString,int32> Anchors;
 TArray<int32> FieldRows;
 FProcMeshSection Groups[5];
 int32 Rate=30;
 // The V rig leaves an entire sector open for the optical slide. Fit
 // overlapping bore liners to the moving carriages, behind its plungers.
 // Dimensions are rest-space centimetres. Keep the centre open for the lens.
 void FitLiners(const FColor* Palette){
  auto& Mesh=Groups[0];
  auto Band=[&](int32 Row,double Radius,double Low,double High,double Depth,int32 Tint){
   constexpr int32 Sides=96;
   const FVector2D UV(Row%256,Row/256);
   const double Inner=Radius-Depth;
   auto Strip=[&](double R0,double Z0,double R1,double Z1){
    const int32 Base=Mesh.ProcVertexBuffer.AddDefaulted(2*(Sides+1));
    for(int32 J=0;J<=Sides;++J){
     const double A=2.*UE_DOUBLE_PI*(J%Sides)/Sides;
     const FVector Dir(FMath::Cos(A),FMath::Sin(A),0.);
     const FVector N=(Dir*(Z1-Z0)+FVector::UpVector*(R0-R1)).GetSafeNormal();
     for(int32 Side=0;Side<2;++Side){
      auto& V=Mesh.ProcVertexBuffer[Base+2*J+Side];
      V.Position=Dir*(Side?R1:R0)+FVector::UpVector*(Side?Z1:Z0);
      V.Normal=FVector::UpVector;
      V.Tangent=FProcMeshTangent(1.,0.,0.);
      V.Color=Palette[Tint];
      V.UV0=UV;
      V.UV1=FVector2D(N.X,N.Y);
      V.UV2=FVector2D(N.Z,0.);
     }
     if(J<Sides){
      const uint32 I=Base+2*J;
      Mesh.ProcIndexBuffer.Append({I,I+2,I+1,I+1,I+2,I+3});
     }
    }
   };
   Strip(Radius,Low,Radius,High);
   Strip(Radius,High,Inner,High);
   Strip(Inner,High,Inner,Low);
   Strip(Inner,Low,Radius,Low);
  };
  // First sector of each telescoping sleeve. 11 sectors per sleeve.
  // Leave radial running clearance and overlap each stroke by 22 cm.
  for(int32 I=0;I<4;++I){
   const double R=494.+2.*I;
   Band(1538+11*I,R,-62.,62.,1.2,0);
   Band(1538+11*I,R+.4,55.,59.,.6,1);
  }
  // Extend the two end seals only after the hinged shields have cleared.
  Band(1538,519.,-72.,-40.,26.,2);
  Band(1571,519.,40.,73.,20.,2);
  // Subsequent courses travel intact. Bridge the transverse gaps below
  // both flanges as well as the cut-out behind each reflector.
  constexpr int32 Courses[]={1582,1671,1774,1855};
  constexpr double Heights[]={200.,300.,600.,1800.};
  for(int32 I=0;I<4;++I){
   const double H=Heights[I];
   Band(Courses[I],498.,1.,H-1.,3.,0);
   Band(Courses[I],531.,9.,42.,34.,2);
   Band(Courses[I],531.,H-49.,H-10.,34.,2);
   Band(Courses[I],518.,-3.,11.,22.,0);
  }
 }
 bool Decode(const FString& Path){
  TArray<uint8> Bytes;
  if(!FFileHelper::LoadFileToArray(Bytes,*Path)||Bytes.Num()<4*sizeof(int32))return false;
  FMemoryReader Reader(Bytes);
  int32 Magic=0,Slots=0,Count=0;
  Reader<<Magic<<Rate<<Slots<<Count;
  if(Magic!=0x52494634 || Slots!=4767 || Count!=953 || Rate!=30)return false;
  for(int32 K=0;K<9;++K){
   int32 Address;Reader<<Address;
   Anchors.Add(K<5?FString::Printf(TEXT("Lift%d"),K):FString::Printf(TEXT("Socket%d"),K-5),Address);
  }
  if(Magic==0x52494634)for(int32 K=0;K<8;++K){
   int32 Address;Reader<<Address;
   if(Address<0||Address>=Slots)return false;
   Anchors.Add(FString::Printf(TEXT("Sphere%d"),K),Address);
  }
  FColor Pigments[20];
  for(int32 K=0;K<20;++K){
   float R,G,B;Reader<<R<<G<<B;
   Pigments[K]=FLinearColor(R,G,B).ToFColor(false);
   Pigments[K].A=uint8(K);
  }
  for(int32 C=0;C<Count;++C){
   int32 N,M,Zone;Reader<<N<<M<<Zone;
   if(N<0||M<0||M%3||Reader.IsError())return false;
   const int64 End=Reader.Tell()+int64(N)*sizeof(FLanceVertex)+int64(M)*sizeof(uint32);
   if(End>Bytes.Num())return false;
   // The first 481 chunks each correspond to exactly one deck pivot.
   // Native components own the adjustable feet, workshop bays and deck.
   if((C<52&&C%13<3)||(C>=52&&C<64)||(C>=250&&C<=478)||C==480){
    Reader.Seek(End);
    continue;
   }
   // Roof mechanisms 481..504 are fully stowed at commissioning.
   auto& Group=Groups[C>=481&&C<=504?4:FMath::Clamp(Zone-4,0,3)];
   const int32 First=Group.ProcVertexBuffer.AddDefaulted(N);
   const auto* Vertices=(const FLanceVertex*)(Bytes.GetData()+Reader.Tell());
   Reader.Seek(Reader.Tell()+N*sizeof(FLanceVertex));
   for(int32 I=0;I<N;++I){
    auto& D=Group.ProcVertexBuffer[First+I];
    const auto& V=Vertices[I];
    if(V.Tint==19.f && FMath::Abs(V.Z)<8.f && V.Y<0.f && V.Y>-92.f)
     FieldRows.AddUnique(int32(V.Row));
    D.Position=FVector(V.X,V.Y,V.Z);
    D.Normal=FVector::UpVector;
    D.Tangent=FProcMeshTangent(1.,0.,0.);
    D.Color=Pigments[V.Tint==17.f?5:int32(V.Tint)];
    D.UV0=FVector2D(int32(V.Row)%256,int32(V.Row)/256);
    D.UV1=FVector2D(V.NX,V.NY);D.UV2=FVector2D(V.NZ,0);
   }
   const int32 Start=Group.ProcIndexBuffer.AddUninitialized(M);
   Reader.Serialize(Group.ProcIndexBuffer.GetData()+Start,M*sizeof(uint32));
   // The preview-to-deck axis exchange reverses triangle winding.
   for(int32 I=Start;I<Start+M;I+=3){
    auto* Tri=Group.ProcIndexBuffer.GetData()+I;
    Swap(Tri[1],Tri[2]);
    for(int J=0;J<3;++J)Tri[J]+=First;
   }
  }
  FitLiners(Pigments);
  Bodies.SetNum(Slots);
  for(auto& Track:Bodies){
   int32 N;Reader<<N;
   if(N<=0||N>=20000||Reader.IsError())return false;
   Track.Keys.SetNumUninitialized(N);
   Reader.Serialize(Track.Keys.GetData(),N*sizeof(FLanceSample));
  }
  return !Reader.IsError()&&Reader.AtEnd();
 }
};
struct FLanceRuntime {
 AActor* Owner=nullptr;
 TWeakObjectPtr<AActor> Display;
 TWeakObjectPtr<AActor> Foundation;
 void ReleaseDisplay(){
  if(auto* Rig=Display.Get()){
   Rig->SetActorHiddenInGame(true);
   Rig->SetActorEnableCollision(false);
   Rig->Destroy();
  }
  // The rig actor is gone. Queue the pose texture release while the renderer
  // is alive, after the queued pose uploads and component unregisters.
  if (Transforms.IsValid())
  {
   Transforms->ReleaseResource();
   Transforms.Reset();
  }
  Display.Reset();
  Foundation.Reset();
  Owner=nullptr;Skin=nullptr;Paint=nullptr;
 }
 TFuture<TUniquePtr<FLancePrepared>> Prepared;
 FLanceRuntime(){
  auto Plugin=IPluginManager::Get().FindPlugin(TEXT("FactoryOutpost"));
  if(!Plugin)return;
  FString File=Plugin->GetContentDir()/TEXT("Lance.bin");
  Prepared=Async(EAsyncExecution::ThreadPool,[File](){
   auto Data=MakeUnique<FLancePrepared>();
   if(!Data->Decode(File))Data.Reset();
   return Data;
  });
 }
 UStaticMeshComponent* Reflectors[8]={};
 int32 ReflectorRows[8]={};
 FVector CentreOffset=FVector::ZeroVector;
 double ReflectorScale=1.;
 TArray<FLancePath> Bodies;
 TMap<FString,int32> Anchors;
 TArray<float> PoseBuffer;
 TStrongObjectPtr<UTexture2D> Transforms;
 UMaterialInstanceDynamic* Paint=nullptr;
 UProceduralMeshComponent* Skin=nullptr;
 // Lighting is sampled from the same baked tracks as the emitters so
 // a reverse stroke or paused frame never leaves a floating highlight.
 static constexpr int32 SparkCount=440;
 TArray<int32> FieldRows;
 UPointLightComponent* Couplers[4]={};
 UPointLightComponent* Arcs[6]={};
 UPointLightComponent* AddGlow(FLinearColor Colour,float Radius){
  auto* L=NewObject<UPointLightComponent>(Owner);
  L->SetMobility(EComponentMobility::Movable);
  L->SetupAttachment(Skin);
  L->SetLightColor(Colour,false);
  L->SetCastShadows(false);
  L->bUseInverseSquaredFalloff=false;
  L->LightFalloffExponent=2.4f;
  L->SetAttenuationRadius(Radius);
  L->SetIntensity(0.f);
  Owner->AddInstanceComponent(L);
  L->RegisterComponent();
  return L;
 }
 void Illuminate(float Seconds){
  int32 N=0;
  for(int32 Row:FieldRows){
   const float* Pos=PoseBuffer.GetData()+16*Row;
   if(Pos[12]>=99900.f||Pos[11]<1200.f)continue;
   const FVector P(Pos[3],Pos[7],Pos[11]);
   // Select the lower pole on each outer bank, separated from the
   // two return circuits. Emit towards the middle of the air gap.
   if(FMath::Abs(P.Z-6118.8)<5.) continue;
   const FVector Centre=P-FVector(Pos[1],Pos[5],Pos[9])*47.;
   bool Nearby=false;
   for(int32 J=0;J<N;J++)
    if(FVector::DistSquared(Couplers[J]->GetRelativeLocation(),Centre)<325.*325.)Nearby=true;
   if(Nearby)continue;
   const float Gain=FMath::Clamp(float(P.Z-1300.)/8300.f,0.f,1.f);
   const float Strength=FMath::Clamp(FMath::Abs(Pos[10]),0.f,1.f);
   auto* L=Couplers[N++];
   L->SetRelativeLocation(Centre);
   L->SetIntensity(Strength*(1.5f+5.65f*Gain)*(1.f+.086f*FMath::Sin(Seconds*6.2f+float(N))));
   if(N==4)break;
  }
  for(;N<4;N++) Couplers[N]->SetIntensity(0.f);
  N=0;
  for(int32 K=Bodies.Num()-SparkCount-1;K<Bodies.Num()-1 && N<6;K+=10){
   const float* M=PoseBuffer.GetData()+16*K;
   if(M[12]>=99900.f)continue;
   auto* L=Arcs[N++];
   const FVector P(M[3],M[7],M[11]);
   L->SetRelativeLocation(P+FVector(P.X,P.Y,0.).GetSafeNormal()*13.);
   L->SetIntensity(7.1f+4.3f*FMath::Sin(Seconds*72.f+float(K)));
  }
  for(;N<6;N++) Arcs[N]->SetIntensity(0.f);
 }
 int32 Rate=30;
 float LastSeconds=-100;

 static float PilotEnd(int32 I){return UOutpostLayoutLibrary::GetMotionEnd(I);}
 static float PilotEase(float V,float A,float B){float T=FMath::Clamp((V-A)/(B-A),0.f,1.f);return T*T*(3-2*T);}
 // UE builds a CPU render proxy for every section at registration, even
 // invisible ones. Give each late bank its own component and register once.
 FProcMeshSection Stowed[4];
 UProceduralMeshComponent* Banks[4]={};
 UProceduralMeshComponent* RegisterLayer(USceneComponent* Parent,FProcMeshSection& Group){
  auto* Mesh=NewObject<UProceduralMeshComponent>(Owner,NAME_None,RF_Transient);
  Owner->AddInstanceComponent(Mesh);
  Mesh->SetupAttachment(Parent);
  Mesh->SetMobility(EComponentMobility::Movable);
  Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Mesh->SetCanEverAffectNavigation(false);
  Mesh->bUseComplexAsSimpleCollision=false;
  Mesh->SetMaterial(0,Paint);
  FProcMeshSection Shell;
  Shell.SectionLocalBox=FBox(FVector(-8500,-8500,-1400),FVector(8500,8500,40000));
  Shell.bEnableCollision=false;
  Group.SectionLocalBox=Shell.SectionLocalBox;
  Group.bEnableCollision=false;
  Mesh->SetProcMeshSection(0,Shell);
  *Mesh->GetProcMeshSection(0)=MoveTemp(Group);
  Mesh->RegisterComponent();
  return Mesh;
 }
 bool Load(USceneComponent* BaseFrame,UStaticMesh* Artifact){
  const double StartTime=FPlatformTime::Seconds();
  if(!Prepared.IsValid())return false;
  auto Data=Prepared.Consume();
  if(!Data)return false;
  const double WaitTime=FPlatformTime::Seconds()-StartTime;
  Bodies=MoveTemp(Data->Bodies);
  Anchors=MoveTemp(Data->Anchors);
  FieldRows=MoveTemp(Data->FieldRows);
  Rate=Data->Rate;
  auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/FactoryOutpost/Works/M_Lance.M_Lance"));
  if(!Base)return false;
  // A clearance highlight changes custom depth on the building's primitives.
  // Changing it on a procedural layer re-uploads the whole vertex/index bank.
  // Keep the animated, collision-free geometry on a local visual actor. The
  // tangible deck, collision, clearance, terminals and workshop seats stay put.
  Foundation=BaseFrame->GetOwner();
  FActorSpawnParameters Spawn;
  Spawn.ObjectFlags|=RF_Transient;
  Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  Spawn.Owner=Foundation.Get();
  Owner=BaseFrame->GetWorld()->SpawnActor<AActor>(AActor::StaticClass(),BaseFrame->GetComponentTransform(),Spawn);
  if(!Owner)return false;
  Display=Owner;
  auto* Anchor=NewObject<USceneComponent>(Owner,NAME_None,RF_Transient);
  Anchor->SetMobility(EComponentMobility::Movable);
  Owner->AddInstanceComponent(Anchor);
  Owner->SetRootComponent(Anchor);
  Anchor->SetupAttachment(BaseFrame);
  Anchor->RegisterComponent();
  PoseBuffer.SetNumZeroed(1024*32*4);
  UTexture2D* Tex=UTexture2D::CreateTransient(1024,32,PF_A32B32G32R32F);
  Transforms.Reset(Tex);
  Tex->SRGB=false;Tex->Filter=TF_Nearest;Tex->NeverStream=true;Tex->UpdateResource();

  Paint=UMaterialInstanceDynamic::Create(Base,Owner);
  Paint->SetTextureParameterValue(TEXT("RigTex"),Tex);
  Paint->SetScalarParameterValue(TEXT("Yaw"),FMath::DegreesToRadians(float(BaseFrame->GetComponentRotation().Yaw)));
  for(int32 K=1;K<5;++K)Stowed[K-1]=MoveTemp(Data->Groups[K]);
  Skin=RegisterLayer(Anchor,Data->Groups[0]);
  if(Artifact){
   CentreOffset=Artifact->GetBounds().Origin;
   ReflectorScale=38./FMath::Max(1.,double(Artifact->GetBounds().BoxExtent.GetMax()));
  }
  for(int32 I=0;I<8;++I){
   ReflectorRows[I]=Anchors.FindChecked(FString::Printf(TEXT("Sphere%d"),I));
   if(!Artifact)continue;
   auto* Part=NewObject<UStaticMeshComponent>(Owner,NAME_None,RF_Transient);
   Owner->AddInstanceComponent(Part);
   Part->SetupAttachment(Skin);
   Part->SetMobility(EComponentMobility::Movable);
   Part->SetStaticMesh(Artifact);
   Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   Part->SetCanEverAffectNavigation(false);
   Part->SetGenerateOverlapEvents(false);
   Part->SetVisibility(false);
   Part->RegisterComponent();
   Reflectors[I]=Part;
  }

  for(auto& L:Couplers)L=AddGlow(FLinearColor(.014f,.50f,1.f),490.f);
  for(auto& L:Arcs)L=AddGlow(FLinearColor(1.f,.39f,.076f),196.f);

  UE_LOG(LogOutpostRig,Display,TEXT("Lance rig ready: %d pivots at %d Hz, wait %.1f ms, total %.1f ms, artifact %s"),Bodies.Num(),Rate,WaitTime*1000.,(FPlatformTime::Seconds()-StartTime)*1000.,*GetNameSafe(Artifact));
  return true;
 }
 void Apply(float Seconds){
  if (!Display.IsValid() || !Transforms.IsValid() || Seconds == LastSeconds) return;
  const float Frame=Seconds*Rate;
  for(int32 K=0;K<Bodies.Num();++K){
   FLancePath& Track=Bodies[K];
   const auto& Keys=Track.Keys;
   int32& Id=Track.Index;
   while(Id>0&&Keys[Id].Frame>Frame)--Id;
   while(Id+1<Keys.Num()&&Keys[Id+1].Frame<=Frame)++Id;
   const auto& A=Keys[Id];
   const auto& B=Keys[FMath::Min(Id+1,Keys.Num()-1)];
   float* Out=PoseBuffer.GetData()+16*K;
   if(A.Frame==B.Frame||FMath::Abs(A.M[12]-B.M[12])>400.f){
    FMemory::Memcpy(Out,A.M,sizeof(A.M));continue;
   }
   const float Alpha=(Frame-A.Frame)/(B.Frame-A.Frame);
   float BasisChange=0;
   for(int32 I=0;I<13;++I){
    const float Change=B.M[I]-A.M[I];
    Out[I]=A.M[I]+Change*Alpha;
    if(I<12 && I%4!=3) BasisChange+=Change*Change;
   }
   // Fast guide rollers can rotate nearly a quarter turn in one 30 Hz
   // interval. Matrix interpolation by itself would squash their teeth.
   if(BasisChange>.00008f&&Alpha>0.f&&Alpha<1.f&&K<Bodies.Num()-SparkCount-1){
    const auto Extract=[](const float* Data){
     FMatrix Matrix=FMatrix::Identity;
     for(int32 I=0;I<3;++I)for(int32 J=0;J<3;++J)Matrix.M[J][I]=Data[4*I+J];
     return FTransform(Matrix);
    };
    const FTransform Start=Extract(A.M),End=Extract(B.M);
    const FQuat R=FQuat::Slerp(Start.GetRotation(),End.GetRotation(),Alpha);
    const FVector S=FMath::Lerp(Start.GetScale3D(),End.GetScale3D(),Alpha);
    const FMatrix Result=FTransform(R,FVector::ZeroVector,S).ToMatrixWithScale();
    for(int32 I=0;I<3;++I)for(int32 J=0;J<3;++J)Out[4*I+J]=float(Result.M[J][I]);
   }
  }
  // Lance.bin stores preview XZY = platform YXZ. Convert the complete
  // affine rows AFTER quaternion interpolation, before both light and skin
  // updates. Platform yaw is applied separately by the material.
  for(int32 K=0;K<Bodies.Num();++K){
   float* P=PoseBuffer.GetData()+16*K;
   for(int32 J=0;J<4;++J)Swap(P[J],P[4+J]);
  }
  for(int32 I=0;I<8;++I){
   float* P=PoseBuffer.GetData()+16*ReflectorRows[I];
   const bool Visible=P[12]<99900.f&&P[11]>P[12]+38.f;
   P[12]=100000.f; // retire the studio stand-in, retain the socket and clamps
   auto* Part=Reflectors[I];
   if(!Part)continue;
   if(Visible){
    const FVector Pivot(P[3],P[7],P[11]);
    const FQuat Q=FRotationMatrix::MakeFromXZ(FVector(P[1],P[5],P[9]),FVector(P[2],P[6],P[10])).ToQuat();
    Part->SetRelativeTransform(FTransform(Q,Pivot-Q.RotateVector(CentreOffset*ReflectorScale),FVector(ReflectorScale)));
   }
   if(Part->IsVisible()!=Visible)Part->SetVisibility(Visible);
  }
  for(int32 I=0;I<4;++I){
   const bool Show=Seconds>(I==3?0.f:PilotEnd(I+5)+4.f);
   if(Show&&!Banks[I])Banks[I]=RegisterLayer(Skin,Stowed[I]);
   if(Banks[I]&&Banks[I]->IsMeshSectionVisible(0)!=Show)Banks[I]->SetMeshSectionVisible(0,Show);
  }
  Illuminate(Seconds);
  const float Shot=Seconds-242.f;
  const float Glow=PilotEase(Shot,0,2.84f)*(1-PilotEase(Shot,3,4.9f));
  Paint->SetScalarParameterValue(TEXT("Energy"),Glow*2.f);
  const int32 ByteCount=PoseBuffer.Num()*sizeof(float);
  uint8* Values=(uint8*)FMemory::Malloc(ByteCount);
  FMemory::Memcpy(Values,PoseBuffer.GetData(),ByteCount);
  Transforms->UpdateTextureRegions(0,1,new FUpdateTextureRegion2D(0,0,0,0,1024,32),1024*16,16,Values,
    [](uint8* Ptr,const FUpdateTextureRegion2D* Regions){FMemory::Free(Ptr);delete Regions;});
  LastSeconds=Seconds;
 }
};
