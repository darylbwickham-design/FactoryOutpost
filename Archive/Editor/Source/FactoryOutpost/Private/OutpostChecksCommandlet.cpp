#include "OutpostChecksCommandlet.h"
#include "OutpostDeckGeometry.h"
#include "OutpostShell.h"
#include "OutpostHullComponent.h"
#include "OutpostDisplay.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "GameFramework/Actor.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/PackageName.h"
#include "Misc/FileHelper.h"
#include "OutpostRegistrySettings.h"
#include "OutpostPolicy.h"

DEFINE_LOG_CATEGORY_STATIC(LogOutpostChecks,Display,All);

UOutpostChecksCommandlet::UOutpostChecksCommandlet()
{
    IsClient=false;
    IsServer=false;
    IsEditor=true;
    LogToConsole=true;
}
int32 UOutpostChecksCommandlet::Main(const FString& Params)
{
    int32 Bad=0,Checks=0;
    const auto Verify=[&](bool Ok,const FString& Label)
    {
        ++Checks;
        if (!Ok) { ++Bad; UE_LOG(LogOutpostChecks,Error,TEXT("OutpostQA failed %s"),*Label); }
        else UE_LOG(LogOutpostChecks,Display,TEXT("OutpostQA passed %s"),*Label);
    };
    auto& Framework=FAutomationTestFramework::Get();
    for (const FString& Test:TArray<FString>{TEXT("FOutpostProfileTest"),TEXT("FOutpostShellTest"),TEXT("FOutpostPortTest"),TEXT("FOutpostRegistryTest")})
    {
        if (!Framework.ContainsTest(Test)) { Verify(false,TEXT("missing test ")+Test); continue; }
        Framework.StartTestByName(Test,0);
        if (!GIsAutomationTesting) { Verify(false,TEXT("unable to start ")+Test); continue; }
        FAutomationTestExecutionInfo Info;
        const bool Passed=Framework.StopTest(Info);
        Verify(Passed && Info.GetErrorTotal()==0,Test);
        for (const auto& Entry:Info.GetEntries()) if (Entry.Event.Type!=EAutomationEventType::Info)
            UE_LOG(LogOutpostChecks,Display,TEXT("OutpostQA %s %s"),*Test,*Entry.Event.Message);
    }
    Verify(AOutpostDisplay::HasRigSource(),TEXT("RIF4 packaged input header"));
    const auto Plugin=IPluginManager::Get().FindPlugin(TEXT("FactoryOutpost"));
    if (!Plugin) return 2;
    TArray<FString> Assets;
    const FString Content=FPaths::ConvertRelativePathToFull(Plugin->GetContentDir());
    IFileManager::Get().FindFilesRecursive(Assets,*Content,TEXT("*.uasset"),true,false);
    Verify(Assets.Num()==42,FString::Printf(TEXT("asset count %d"),Assets.Num()));
    Assets.Sort();
    for (auto Path:Assets)
    {
        Path=FPaths::ConvertRelativePathToFull(Path);
        FString LongName;
        if (!FPackageName::TryConvertFilenameToLongPackageName(Path,LongName)) { Verify(false,Path); continue; }
        const FString Obj=LongName+TEXT(".")+FPaths::GetBaseFilename(Path);
        Verify(LoadObject<UObject>(nullptr,*Obj)!=nullptr,Obj);
    }

    FString Json,Why;
    auto* Service=NewObject<UOutpostProfileAsset>();
    Service->Plugin=TEXT("FoundryLab");
    Service->ProviderId=TEXT("FoundryLab.Service");
    Service->ProfileId=TEXT("FoundryLab.Profile.Service");
    Service->BaseProfileId=TEXT("FactoryOutpost.Profile.Vanilla");
    Service->Mode=EOutpostProfileMode::Extend;
    const bool Parsed=FFileHelper::LoadFileToString(Json,*(FPaths::ProjectDir()/TEXT("FoundryLab.Profile.Service.json")))
        && OutpostPolicy::ParseSettings(Json,*Service,Why) && GetDefault<UOutpostProviderRegistry>()->Validate(Service,Why);
    Verify(Parsed && Service->Settings.Num()==2,TEXT("external service JSON and manifest validation ")+Why);
    UOutpostProfile* Vanilla=NewObject<UOutpostProfile>();
    auto* Modified=DuplicateObject<UOutpostProfile>(Vanilla,Service);
    TSet<FString> Edits;
    for (const auto& Ed:Service->Settings) Verify(OutpostPolicy::Write(*Modified,Ed,Edits,Why),Ed.Target.ToString());
    Verify(Modified->LinkedStorageRange==4200.f && !Modified->IsFeatureEnabled(EOutpostFeature::LinkedStorage)
        && Modified->IsInputEnabled(TEXT("factoryoutpost.input.05")) && !Modified->IsInputEnabled(TEXT("factoryoutpost.input.06"))
        && Vanilla->LinkedStorageRange==3500.f && Vanilla->IsInputEnabled(TEXT("factoryoutpost.input.06")),TEXT("service edits isolated from vanilla"));

    const auto Options=UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false)
        .CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* W=UWorld::CreateWorld(EWorldType::EditorPreview,false,TEXT("IsolatedOutpostChecks"),nullptr,true,ERHIFeatureLevel::Num,&Options);
    if (!W || !W->GetPhysicsScene()) { Verify(false,TEXT("empty physics world")); return 3; }
    AActor* Owner=W->SpawnActor<AActor>();
    if (!Owner) return 4;
    auto* Root=NewObject<USceneComponent>(Owner);
    Owner->SetRootComponent(Root);
    Root->RegisterComponent();
    Owner->SetActorLocationAndRotation(FVector(333.,-777.,500.),FRotator(0.,37.,0.));
    auto Deck=OutpostDeckFrame(*Owner);
    const auto Trace=[&](FVector P,FVector Q)
    {
        FHitResult Hit;
        return W->LineTraceSingleByChannel(Hit,Deck.TransformPosition(P),Deck.TransformPosition(Q),ECC_Pawn)
            && Hit.GetActor()==Owner;
    };
    const auto Obstacle=[&](FVector P,FVector Half,bool Floor)
    {
        auto* A=W->SpawnActor<AActor>();
        auto* Box=NewObject<UBoxComponent>(A);
        A->SetRootComponent(Box);
        Box->SetMobility(Floor?EComponentMobility::Static:EComponentMobility::Movable);
        Box->SetBoxExtent(Half);
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Box->SetCollisionObjectType(Floor?ECC_WorldStatic:ECC_Vehicle);
        Box->SetWorldLocationAndRotation(Deck.TransformPosition(P),Deck.GetRotation());
        Box->RegisterComponent();
        return A;
    };
    FOutpostShell Shell;
    FOutpostSettlement State;
    for (int32 Pose=0;Pose<=8;++Pose)
    {
        if (Pose==1)
        {
            auto* Vehicle=Obstacle(FVector(520,0,220),FVector(40,40,40),false);
            Verify(OutpostSettle(*Owner,State,1) && State.Installed==0 && State.Pending==1,TEXT("occupied vehicle holds old shell"));
            Verify(!OutpostSettle(*Owner,State,1),TEXT("identical obstruction does not republish"));
            W->DestroyActor(Vehicle);
        }
        const double Start=FPlatformTime::Seconds();
        const bool Settled=OutpostSettle(*Owner,State,Pose);
        Shell.Sync(*Owner,State);
        const auto Name=FString::Printf(TEXT("pose %d "),Pose);
        Verify(Settled && State.Installed==Pose && State.Pending==INDEX_NONE,Name+TEXT("settled"));
        Verify(!OutpostSettle(*Owner,State,Pose),Name+TEXT("idempotent"));
        const auto Before=Shell.Bodies[0];
        Shell.Sync(*Owner,State);
        Verify(Before.IsValid() && Before==Shell.Bodies[0],Name+TEXT("unchanged body retained"));
        Verify(Trace(FVector(620,0,100),FVector(400,0,100))==(Pose>0),Name+TEXT("radial drum"));
        if (Pose==0) Verify(Trace(FVector(0,0,120),FVector(0,0,-5)),Name+TEXT("shutter"));
        if (Pose>=6) Verify(!Trace(FVector(0,0,5100),FVector(0,0,4400)),Name+TEXT("open bore"));
        if (Pose==8)
        {
            Verify(Trace(FVector(550,-952.63,21390),FVector(550,-952.63,20720)),Name+TEXT("upper fin"));
            Verify(!Trace(FVector(1300,0,19100),FVector(1300,0,18900)),Name+TEXT("crown gap"));
        }
        UE_LOG(LogOutpostChecks,Display,TEXT("OutpostQA single editor run pose %d checks %.3f ms"),Pose,(FPlatformTime::Seconds()-Start)*1000.);
    }
    TArray<uint8> Saved;
    {FMemoryWriter Writer(Saved); Writer.ArIsSaveGame=true; FOutpostSettlement::StaticStruct()->SerializeItem(Writer,&State,nullptr);}
    FOutpostSettlement Loaded;
    {FMemoryReader Reader(Saved); Reader.ArIsSaveGame=true; FOutpostSettlement::StaticStruct()->SerializeItem(Reader,&Loaded,nullptr);}
    Shell.Retire();
    Verify(!Trace(FVector(620,0,100),FVector(400,0,100)),TEXT("retired shell clears"));
    Shell.Sync(*Owner,Loaded);
    Verify(Loaded.Installed==8 && Loaded.Revision==State.Revision && Trace(FVector(620,0,100),FVector(400,0,100)),TEXT("settlement memory roundtrip"));
    Shell.Retire();

    Verify(!OutpostEntrances(*Owner,Deck,nullptr),TEXT("unbacked entrances rejected"));
    auto* Front=Obstacle(FVector(3100,0,-300),FVector(790,540,100),true);
    auto* Rear=Obstacle(FVector(-4100,0,-640),FVector(790,540,100),true);
    TArray<FOutpostDeckPart> Parts;
    Verify(OutpostEntrances(*Owner,Deck,nullptr),TEXT("rotated unequal landing levels"));
    Verify(OutpostEntrances(*Owner,Deck,&Parts) && Parts.ContainsByPredicate([](const auto& Part){return Part.Kind==11;}),TEXT("tall landing builds a climb volume"));
    auto* Block=Obstacle(FVector(-4120,0,-400),FVector(30,30,30),false);
    Verify(!OutpostEntrances(*Owner,Deck,nullptr),TEXT("unrelated obstruction rejected"));
    W->DestroyActor(Block);
    Verify(OutpostEntrances(*Owner,Deck,nullptr),TEXT("approach clears after obstruction removal"));
    W->DestroyActor(Rear);
    Verify(!OutpostEntrances(*Owner,Deck,nullptr),TEXT("missing rear landing rejected"));
    W->DestroyActor(Front);
    for (const int32 Yaw:{0,45,90,180,277})
    {
        Owner->SetActorRotation(FRotator(0.,Yaw,0.));
        Deck=OutpostDeckFrame(*Owner);
        const FString Name=FString::Printf(TEXT("yaw %d "),Yaw);
        Front=Obstacle(FVector(3100,0,-730),FVector(790,540,100),true);
        Rear=Obstacle(FVector(-4100,0,-300),FVector(790,540,100),true);
        Verify(OutpostEntrances(*Owner,Deck,nullptr),Name+TEXT("front high and rear low"));
        Block=Obstacle(FVector(3150,0,-400),FVector(30,30,30),false);
        Verify(!OutpostEntrances(*Owner,Deck,nullptr),Name+TEXT("front obstruction rejected"));
        W->DestroyActor(Block);
        W->DestroyActor(Front);
        Verify(!OutpostEntrances(*Owner,Deck,nullptr),Name+TEXT("missing front landing rejected"));
        W->DestroyActor(Rear);
        auto* Level=Obstacle(FVector(0,0,-290),FVector(4700,1500,100),true);
        Verify(OutpostEntrances(*Owner,Deck,nullptr),Name+TEXT("both flat landings"));
        W->DestroyActor(Level);
    }
    W->DestroyWorld(false);
    UE_LOG(LogOutpostChecks,Display,TEXT("OutpostQA total %d failures %d"),Checks,Bad);
    return Bad?1:0;
}
