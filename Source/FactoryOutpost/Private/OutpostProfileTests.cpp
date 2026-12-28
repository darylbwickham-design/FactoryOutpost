#include "OutpostProfile.h"
#include "OutpostProvider.h"
#include "OutpostLayoutLibrary.h"
#include "OutpostPhysicalModels.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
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
#endif
