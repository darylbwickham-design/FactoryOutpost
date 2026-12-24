#include "OutpostProfile.h"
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
#endif
