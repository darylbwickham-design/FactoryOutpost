#include "FoundryChecksCommandlet.h"
#include "FoundryLabExample.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostWorldSubsystem.h"
#include "Interfaces/IPluginManager.h"
#include "UObject/UnrealType.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
DEFINE_LOG_CATEGORY_STATIC(LogFoundryChecks, Log, All);

UFoundryChecksCommandlet::UFoundryChecksCommandlet()
{
    IsClient=false; IsServer=false; IsEditor=true; LogToConsole=true;
}

int32 UFoundryChecksCommandlet::Main(const FString& Params)
{
    int32 Pass=0,Fail=0;
    FString Notes;
    const bool Negative=FParse::Param(FCommandLine::Get(),TEXT("FoundryReject"));
    auto Check=[&](bool Ok,const FString& Title){
        Notes+=(Ok?TEXT("PASS "):TEXT("FAIL "))+Title+TEXT("\n");
        if (Ok) {++Pass; UE_LOG(LogFoundryChecks,Display,TEXT("FOCHECK PASS %s"),*Title);}
        else {++Fail; UE_LOG(LogFoundryChecks,Error,TEXT("FOCHECK FAIL %s"),*Title);}
        return Ok;
    };
    Check(!IPluginManager::Get().FindPlugin(TEXT("FactoryParts")).IsValid() &&
        !FModuleManager::Get().IsModuleLoaded(TEXT("FactoryParts")) && !UOutpostPlan::Bridge(),TEXT("No Parts plugin, loaded module or bridge"));
    for (const TCHAR* Name:{TEXT("FoundryLab"),TEXT("FactoryOutpost"),TEXT("SML")})
        Check(IPluginManager::Get().FindEnabledPlugin(Name).IsValid() && FModuleManager::Get().IsModuleLoaded(FName(Name)),FString(TEXT("Loaded "))+Name);
    const bool Legacy=UOutpostPlan::StartupSelection()==TEXT("FoundryLab.Workshop");
    Check(Legacy || UOutpostPlan::StartupSelection().IsNone(),TEXT("Expected startup scope"));
    const auto* Field=FindFProperty<FObjectPropertyBase>(UOutpostProviderRegistry::StaticClass(),TEXT("Pending"));
    if (!Check(Field!=nullptr,TEXT("Inspect staged snapshot without publishing"))) return 2;
    FString Forward;
    for (int32 Test=Legacy?6:(Negative?5:0); Test<=(Legacy?6:(Negative?5:4)); ++Test)
    {
        const FString Label=FString::Printf(TEXT("case-%d "),Test);
        const auto Options=UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false)
            .CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
        UWorld* W=UWorld::CreateWorld(EWorldType::Editor,false,FName(*FString::Printf(TEXT("FoundryLabWorld%d"),Test)),nullptr,true,ERHIFeatureLevel::Num,&Options);
        if (!Check(W!=nullptr,Label+TEXT("fresh world"))) return 3;
        auto* R=W->GetSubsystem<UOutpostProviderRegistry>();
        auto* P=W->GetSubsystem<UOutpostPlan>();
        if (!Check(R && P && W->GetSubsystem<UOutpostWorldSubsystem>(),Label+TEXT("real Outpost subsystems"))) return 4;
        // SML does not construct gameplay root modules in an editor commandlet.
        // Supply the owner and native offer for this world, then call the actual helpers.
        auto* Source=NewObject<UFoundryTestSource>(W);
        Source->SeedOwner(TEXT("FoundryLab"));
        Check(Source->bRootModule && Source->GetWorld()==W,Label+TEXT("SML world context"));
        FString Error;
        auto Native=UOutpostPlan::NativeProvider(TEXT("FactoryOutpost"),TEXT("FactoryOutpost.Sites"));
        auto& Rift=Native.Definitions.AddDefaulted_GetRef();
        Rift.Id=TEXT("FactoryOutpost.Layout.Rift");
        Rift.bEntry=true;
        Rift.Bounds=FBox(FVector(-4000.,-4000.,-500.),FVector(4000.,4000.,20000.));
        for (const auto& Port:UOutpostLayoutLibrary::GetConveyorAnchors(100.f)) Rift.PhysicalPorts.Add(Port.Id);
        Check(P->RegisterProvider(Native,Error),Label+TEXT("native layout"));
        R->Collect(Error);
        Check(Error.IsEmpty(),Label+TEXT("normal discovery ")+Error);
        if (Test==4) Check(FoundryLab::RegisterService(Source,true,Error),Label+TEXT("extension first"));
        if (Test==1 || Test==3 || Test==4) Check(FoundryLab::RegisterPrimary(Source,Error),Label+TEXT("primary"));
        if (Test==2 || Test==3 || Test==5) Check(FoundryLab::RegisterService(Source,Test!=2,Error),Label+TEXT("service JSON"));
        if (Legacy) Check(FoundryLab::RegisterWorkshop(Source,Error),Label+TEXT("legacy manifest"));
        const bool Applied=P->Finish(Error);
        if (Test==5)
        {
            Check(!Applied && !P->HasApplied() && !Error.IsEmpty() && !R->IsProfileReady() &&
                !Field->GetObjectPropertyValue_InContainer(R),Label+TEXT("wrong base refused without activation ")+Error);
            W->DestroyWorld(false);
            continue;
        }
        if (!Check(Applied && P->HasApplied() && P->GetPlan(),Label+TEXT("finish ")+Error))
        { W->DestroyWorld(false); continue; }
        const auto* Plan=P->GetPlan();
        const auto* Snapshot=Cast<UOutpostProvider>(Field->GetObjectPropertyValue_InContainer(R));
        Check(!R->IsProfileReady() && R->GetOrders().IsEmpty() && R->GetGuide().IsEmpty(),Label+TEXT("nothing published before world binding"));
        Check(R->GetDiagnostics().IsEmpty(),Label+TEXT("no diagnostics"));
        if (Test==0)
            Check(!Snapshot && Plan->Providers.Num()==1 && Plan->Stamp.Structure.Equals(TEXT("A95374991A5E831B4691E17886A5124B9CC6C608"),ESearchCase::IgnoreCase),Label+TEXT("native six-port signature"));
        else if (Check(Snapshot!=nullptr,Label+TEXT("staged definition")))
        {
            Check(Snapshot->HubControl==EOutpostControl::Native && Snapshot->RiftControl==EOutpostControl::Native,Label+TEXT("native controls"));
            if (Test!=2)
            {
                const auto* Progress=Snapshot->Progression.Get();
                const FName Id=Legacy?FName(TEXT("FoundryLab.Sample")):FName(TEXT("FoundryLab.Plates"));
                const auto Track=Plan->Track(TEXT("FoundryLab.Guide"));
                Check(Track.Num()==1 && Track[0]->Shipment==EOutpostShipmentAction::Order && Track[0]->Order==Id &&
                    Track[0]->bEndsTrack && UOutpostProviderLibrary::MotionIndex(Track[0]->Movement)==2,Label+TEXT("one guide order, motion 2"));
                Check(Progress && Progress->Orders.Num()==1 && Progress->Orders[0].Id==Id &&
                    Progress->Orders[0].Cost.Num()==1 && Progress->Orders[0].Cost[0].Amount==10 &&
                    Progress->Orders[0].Cost[0].ItemClass && Progress->Orders[0].Cost[0].ItemClass->GetName()==TEXT("Desc_IronPlate_C") &&
                    Progress->Orders[0].Movements.Num()==1 && Progress->Orders[0].Movements[0]==2,Label+TEXT("ten actual iron plates and one movement"));
            }
            else Check(!Snapshot->Progression && Plan->Track(TEXT("FoundryLab.Guide")).IsEmpty(),Label+TEXT("extension adds no orders"));
            if (Test!=1)
            {
                auto* H=Snapshot->Building.Get();
                Check(H && H->IsInputEnabled(TEXT("factoryoutpost.input.05")) && !H->IsInputEnabled(TEXT("factoryoutpost.input.06")) &&
                    H->IsPadEnabled(TEXT("factoryoutpost.pad.03")) && H->LinkedStorageRange==(Legacy?3500.f:4200.f) &&
                    !H->IsFeatureEnabled(EOutpostFeature::LinkedStorage),Label+TEXT("effective service hardware"));
            }
            if (Test==3) Forward=Plan->Stamp.Structure;
            if (Test==4) Check(!Forward.IsEmpty() && Forward==Plan->Stamp.Structure,Label+TEXT("order-independent plan stamp"));
        }
        Check(!FoundryLab::RegisterPrimary(Source,Error) && !Error.IsEmpty(),Label+TEXT("late registration refused"));
        W->DestroyWorld(false);
    }
    UE_LOG(LogFoundryChecks,Display,TEXT("FOCHECK RESULT passed=%d failed=%d legacy=%d"),Pass,Fail,int32(Legacy));
    Notes+=FString::Printf(TEXT("RESULT pass=%d fail=%d\n"),Pass,Fail);
    const FString File=FPaths::ProjectDir()/TEXT("Check")/(Legacy?TEXT("legacy.txt"):Negative?TEXT("rejection.txt"):TEXT("normal.txt"));
    if (!FFileHelper::SaveStringToFile(Notes,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return 5;
    return Fail?1:0;
}