#include "OutpostProfile.h"
#include "OutpostProvider.h"
#include "OutpostPolicy.h"
#include "OutpostRegistrySettings.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostPhysicalModels.h"
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOutpostLocalPlanTest,"FactoryOutpost.Standalone.Binding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOutpostLocalPlanTest::RunTest(const FString& Parameters)
{
    if (UOutpostPlan::Bridge() || !UOutpostPlan::StartupSelection().IsNone())
    { AddError(TEXT("Run in a clean Outpost-only vanilla project.")); return false; }
    auto* World=NewObject<UWorld>();
    auto Native=UOutpostPlan::NativeProvider(TEXT("FactoryOutpost"),TEXT("FactoryOutpost.Sites"));
    auto& Rift=Native.Definitions.AddDefaulted_GetRef();
    Rift.Id=TEXT("FactoryOutpost.Layout.Rift");
    Rift.bEntry=true;
    Rift.Bounds=FBox(FVector(-4000.,-4000.,-500.),FVector(4000.,4000.,20000.));
    for (const auto& Port:UOutpostLayoutLibrary::GetConveyorAnchors(100.f)) Rift.PhysicalPorts.Add(Port.Id);
    FString Why;
    auto* Local=NewObject<UOutpostPlan>(World);
    TestTrue(TEXT("Register native only"),Local->RegisterProvider(Native,Why));
    TestTrue(TEXT("Finish without other mods"),Local->Finish(Why));
    const auto* Plan=Local->GetPlan();
    if (!Plan) { AddError(Why); return false; }
    TestTrue(TEXT("Previously serialized schema 2 six-input layout"),Plan->Stamp.Schema==2 &&
        Plan->Stamp.Structure.Equals(TEXT("A95374991A5E831B4691E17886A5124B9CC6C608"),ESearchCase::IgnoreCase));
    TestFalse(TEXT("Late registration blocked"),Local->RegisterProvider(Native,Why));
    auto* Broken=NewObject<UOutpostPlan>(World);
    FOutpostPlanOffer Extension;
    Extension.Pack.Id=TEXT("FoundryLab.Profile.Service");
    Extension.Pack.Plugin=TEXT("FoundryLab");
    Extension.Pack.AssetRoot=TEXT("/FoundryLab");
    Extension.Pack.Contract.Id=TEXT("FactoryOutpost.Plan");
    Extension.Pack.Requirements.AddDefaulted_GetRef().Id=TEXT("External.Missing");
    TestTrue(TEXT("Stage unresolved capability"),Broken->RegisterProvider(Extension,Why));
    TestTrue(TEXT("Order independent"),Broken->RegisterProvider(Native,Why));
    TestFalse(TEXT("Missing capability fails closed"),Broken->Finish(Why));
    TestFalse(TEXT("No fallback"),Broken->HasApplied());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOutpostProfileTest, "FactoryOutpost.Profile.Validation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOutpostProfileTest::RunTest(const FString& Parameters)
{
    auto* Profile = NewObject<UOutpostProfile>();
    TArray<FString> Errors;
    TestTrue(TEXT("Vanilla definition validates"), Profile->Validate(Errors));
    TestTrue(TEXT("Missing override keeps conveyors"), Profile->IsFeatureEnabled(EOutpostFeature::ConveyorInputs));
    TestFalse(TEXT("Linked storage defaults off"), Profile->IsFeatureEnabled(EOutpostFeature::LinkedStorage));
    FOutpostFeatureRule Rule;
    Rule.Feature = EOutpostFeature::ConveyorInputs;
    Rule.Override = EOutpostOverride::Disabled;
    Profile->Features.Add(Rule);
    TestFalse(TEXT("Explicit off"), Profile->IsFeatureEnabled(Rule.Feature));
    Profile->Features.Add(Rule);
    TestFalse(TEXT("Duplicate override rejected"), Profile->Validate(Errors));
    Profile->Features.Reset();
    FOutpostOrder A; A.Id = TEXT("sample.a"); A.Prerequisites.Add(TEXT("sample.b"));
    FOutpostOrder B; B.Id = TEXT("sample.b"); B.Prerequisites.Add(TEXT("sample.a"));
    Profile->Orders = {A, B};
    TestFalse(TEXT("Cyclic orders rejected"), Profile->Validate(Errors));
    Profile->Orders[1].Prerequisites.Reset();
    TestTrue(TEXT("Acyclic orders accepted"), Profile->Validate(Errors));
    Profile->Orders[1].Movements.Add(9);
    TestFalse(TEXT("Invalid movement rejected"), Profile->Validate(Errors));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOutpostShellTest,"FactoryOutpost.Collision.Settled",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOutpostShellTest::RunTest(const FString& Parameters)
{
    const double Heights[]={21,516,716,1016,1616,3416,9599,14800,22336};
    for (int32 Pose=0;Pose<9;++Pose)
    {
        const auto Boxes=UOutpostLayoutLibrary::GetSettledBoxes(Pose);
        double Top=0.;
        const auto Solid=[&](FVector Point)
        {
            return Boxes.ContainsByPredicate([&](const FTransform& B)
            {
                return B.InverseTransformPosition(Point).GetAbsMax()<=1.;
            });
        };
        for (const auto& B:Boxes)
        {
            TestTrue(TEXT("Valid half extents"),B.GetScale3D().GetMin()>0.);
            Top=FMath::Max(Top,B.GetLocation().Z+B.GetScale3D().Z);
        }
        TestEqual(TEXT("Highest fitted point"),Top,Heights[Pose]);
        TestEqual(TEXT("Ground drum only when raised"),Solid(FVector(535.,0.,100.)),Pose>0);
        if (Pose==6 || Pose==7) TestFalse(TEXT("Open bore"),Solid(FVector(0.,0.,4800.)));
        if (Pose>=7) TestFalse(TEXT("Open vessel"),Solid(FVector(900.,0.,11000.)));
        if (Pose==8)
        {
            TestTrue(TEXT("Tall fin"),Solid(FVector(550.,-952.63,21000.)));
            TestFalse(TEXT("Crown gap"),Solid(FVector(1300.,0.,19000.)));
        }
    }
    TestTrue(TEXT("Unknown pose has no solid"),UOutpostLayoutLibrary::GetSettledBoxes(9).IsEmpty());
    TestEqual(TEXT("Motion ID"),UOutpostProviderLibrary::MotionIndex(TEXT("FactoryOutpost.Rift.Motion.8")),8);
    TestEqual(TEXT("Reject new motion without a fit"),UOutpostProviderLibrary::MotionIndex(TEXT("FactoryOutpost.Rift.Motion.9")),INDEX_NONE);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOutpostPortTest,"FactoryOutpost.Layout.AllInputMasks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOutpostPortTest::RunTest(const FString& Parameters)
{
    auto* Profile=NewObject<UOutpostProfile>();
    const auto Anchors=UOutpostLayoutLibrary::GetConveyorAnchors(100.f);
    TestEqual(TEXT("Workshop seats"),UOutpostLayoutLibrary::GetEquipmentAnchors().Num(),12);
    TestFalse(TEXT("Unknown pad"),Profile->IsPadEnabled(TEXT("factoryoutpost.pad.13")));
    for (int32 Mask=0;Mask<64;++Mask)
    {
        Profile->Inputs.Reset();
        for (int32 I=0;I<6;++I)
        {
            auto& Rule=Profile->Inputs.AddDefaulted_GetRef();
            Rule.InputId=Anchors[I].Id;
            Rule.Override=(Mask&(1<<I))?EOutpostOverride::Enabled:EOutpostOverride::Disabled;
        }
        TArray<FString> Errors;
        TestTrue(TEXT("Manual route survives all masks"),Profile->Validate(Errors));
        const auto Parts=OutpostModelParts(false,false,Profile);
        const auto Clearance=UOutpostLayoutLibrary::GetBuildingClearance(false,Profile);
        for (int32 I=0;I<6;++I)
        {
            const bool Enabled=(Mask&(1<<I))!=0;
            TestEqual(TEXT("Input frame"),Parts.ContainsByPredicate([&](const auto& P){return P.Id==Anchors[I].Id;}),Enabled);
            const FVector Face=Anchors[I].LocalTransform.GetLocation()+FVector(20.,0.,190.);
            TestEqual(TEXT("Clearance agrees with frames"),Clearance.ContainsByPredicate([&](const auto& C)
            {return C.ClearanceBox.IsInsideOrOn(C.RelativeTransform.InverseTransformPosition(Face));}),Enabled);
        }
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOutpostRegistryTest,"FactoryOutpost.Providers.Contract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOutpostRegistryTest::RunTest(const FString& Parameters)
{
    const auto* Registry=GetDefault<UOutpostProviderRegistry>();
    auto* A=NewObject<UOutpostProfileAsset>();
    A->Plugin=TEXT("WorkshopTest");
    A->ProviderId=TEXT("WorkshopTest.Provider");
    A->ProfileId=TEXT("WorkshopTest.Profile.Ports");
    A->Mode=EOutpostProfileMode::Extend;
    A->BaseProfileId=TEXT("FactoryOutpost.Profile.Vanilla");
    FString Error;
    TestFalse(TEXT("Discovery alone cannot activate a profile"),A->RequestActivation);
    TestTrue(TEXT("Ordinary world"),A->Campaign.IsNone());
    TestFalse(TEXT("Reject empty extension"),Registry->Validate(A,Error));
    const FString Patch=TEXT(R"json({"schema":1,"profile":"WorkshopTest.Profile.Ports","revision":1,"edits":[{"op":"replace","target":"factoryoutpost.input.06","field":"Input","value":0}]})json");
    TestTrue(TEXT("Typed JSON edit"),OutpostPolicy::ParseSettings(Patch,*A,Error));
    TestTrue(TEXT("Ordinary extension"),Registry->Validate(A,Error));
    TestFalse(TEXT("Wrong profile"),OutpostPolicy::ParseSettings(Patch.Replace(TEXT(".Ports"),TEXT(".Other")),*A,Error));
    TestFalse(TEXT("Unknown field"),OutpostPolicy::ParseSettings(Patch.Replace(TEXT("Input"),TEXT("Mesh")),*A,Error));
    TestFalse(TEXT("Unknown operation"),OutpostPolicy::ParseSettings(Patch.Replace(TEXT("replace"),TEXT("delete")),*A,Error));
    TestEqual(TEXT("Failed patches make no changes"),A->Settings.Num(),1);
    A->MinApiMinor=2;
    TestFalse(TEXT("Unsupported minor"),Registry->Validate(A,Error));
    A->MinApiMinor=1;
    A->RiftControl=EOutpostControl::Disabled;
    TestFalse(TEXT("Extension cannot seize a terminal"),Registry->Validate(A,Error));
    A->RiftControl=EOutpostControl::Native;
    A->ProviderId=TEXT("Other.Provider");
    TestFalse(TEXT("Namespace violation"),Registry->Validate(A,Error));
    auto* Stock=NewObject<UOutpostProfile>();
    auto* Copy=DuplicateObject<UOutpostProfile>(Stock,GetTransientPackage(),TEXT("OutpostTestCopy"));
    TSet<FString> Writes;
    if (A->Settings.Num()!=1) return false;
    TestTrue(TEXT("Edit applied to snapshot"),OutpostPolicy::Write(*Copy,A->Settings[0],Writes,Error));
    TestFalse(TEXT("Duplicate target"),OutpostPolicy::Write(*Copy,A->Settings[0],Writes,Error));
    TestTrue(TEXT("Stock retained input"),Stock->IsInputEnabled(TEXT("factoryoutpost.input.06")));
    TestFalse(TEXT("Disabled selected input"),Copy->IsInputEnabled(TEXT("factoryoutpost.input.06")));
    TestTrue(TEXT("Adjacent input intact"),Copy->IsInputEnabled(TEXT("factoryoutpost.input.05")));
    TArray<FString> Issues;
    for (auto Feature:{EOutpostFeature::ManualDelivery,EOutpostFeature::ConveyorInputs})
    {
        auto& Rule=Copy->Features.AddDefaulted_GetRef();
        Rule.Feature=Feature;
        Rule.Override=EOutpostOverride::Disabled;
    }
    TestFalse(TEXT("Native mode needs a delivery route"),Copy->Validate(Issues));
    TestTrue(TEXT("A replacement can own every delivery route"),Copy->ValidatePolicy(Issues,false));
    auto* Policy=NewObject<UOutpostProvider>();
    auto* Progress=NewObject<UOutpostProfile>();
    auto& Payment=Progress->Orders.AddDefaulted_GetRef();
    Payment.Id=TEXT("WorkshopTest.Order");
    Policy->RiftControl=EOutpostControl::Disabled;
    TestFalse(TEXT("Hardware-only policy prevents stranded orders"),OutpostPolicy::ValidateDelivery(Policy,*Progress,true,{},Error));
    Payment.DeliverAtHub=true;
    TestTrue(TEXT("Other terminal remains usable"),OutpostPolicy::ValidateDelivery(Policy,*Progress,true,{},Error));
    TestFalse(TEXT("Unpaid order needs a route"),OutpostPolicy::ValidateDelivery(Policy,*Progress,false,{},Error));
    TestTrue(TEXT("Paid orders survive disabling manual delivery"),OutpostPolicy::ValidateDelivery(Policy,*Progress,false,{Payment.Id},Error));
    Progress->NativeBills.AddDefaulted();
    TestFalse(TEXT("Hardware-only policy prevents stranded bills"),OutpostPolicy::ValidateDelivery(Policy,*Progress,true,{},Error));
    FOutpostProfileState Identity;
    Identity.Id=TEXT("WorkshopTest.Profile.Ports");
    Identity.Fingerprint=TEXT("one");
    auto Peer=Identity;
    TestTrue(TEXT("Matching world"),Peer.Matches(Identity));
    Peer.Extensions.Add(TEXT("Other.Extension"));
    TestFalse(TEXT("Extension change"),Peer.Matches(Identity));
    Peer=Identity;
    Peer.Fingerprint=TEXT("two");
    TestFalse(TEXT("Billing change"),Peer.Matches(Identity));
    return true;
}
#endif
