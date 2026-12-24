#include "OutpostWorldSubsystem.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "FGHUD.h"
#include "UI/FGInteractWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Dom/JsonObject.h"
#include "UObject/StructOnScope.h"
#include "UnrealClient.h"

void UOutpostWorldSubsystem::CaptureNativeSendUI(AFGBuildableSpaceElevator* Elevator,TSharedRef<FJsonObject> Report)
{
    auto* Controller=GetWorld()->GetFirstPlayerController();
    auto* HUD=Controller?Cast<AFGHUD>(Controller->GetHUD()):nullptr;
    if (!HUD || !Elevator) return;
    UClass* WidgetClass=nullptr;
    if (const auto* Field=FindFProperty<FSoftClassProperty>(AFGBuildable::StaticClass(),TEXT("mInteractWidgetSoftClass")))
    {
        auto SoftClass=Field->GetPropertyValue_InContainer(Elevator);
        WidgetClass=Cast<UClass>(SoftClass.LoadSynchronous());
    }
    if (!WidgetClass || !WidgetClass->IsChildOf(UFGInteractWidget::StaticClass())) return;
    if (!NativeSendUiOpened)
    {
        HUD->OpenInteractUI(WidgetClass,Elevator);
        NativeSendUiOpened=true; NativeSendLastAction=GetWorld()->GetTimeSeconds();
    }
    if (!NativeSendWidget)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this,Widgets,WidgetClass,false);
        for (auto* Widget:Widgets)
            if (const auto* Field=FindFProperty<FObjectPropertyBase>(UFGInteractWidget::StaticClass(),TEXT("mInteractObject")))
                if (Field->GetObjectPropertyValue_InContainer(Widget)==Elevator) {NativeSendWidget=Widget;break;}
    }
    Report->SetBoolField(TEXT("nativeSendWidgetBound"),NativeSendWidget!=nullptr);
    if (!NativeSendWidget) return;
    Report->SetStringField(TEXT("nativeSendWidgetClass"),NativeSendWidget->GetClass()->GetPathName());
    TArray<TSharedPtr<FJsonValue>> Functions;
    for (TFieldIterator<UFunction> It(NativeSendWidget->GetClass(),EFieldIteratorFlags::ExcludeSuper);It;++It)
    {
        if (!It->GetName().Contains(TEXT("State")) && !It->GetName().Contains(TEXT("Transition"))) continue;
        FString Signature=It->GetName();
        for (TFieldIterator<FProperty> Param(*It);Param && Param->HasAnyPropertyFlags(CPF_Parm);++Param)
            Signature+=TEXT(" ")+Param->GetCPPType()+TEXT(" ")+Param->GetName();
        Functions.Add(MakeShared<FJsonValueString>(Signature));
    }
    Report->SetArrayField(TEXT("nativeSendWidgetFunctions"),Functions);
    if (NativeSendUiTransitions<2 && GetWorld()->GetTimeSeconds()-NativeSendLastAction>=15.f)
    {
        auto* Function=NativeSendWidget->FindFunction(TEXT("TransitionToNextState"));
        bool NoInputs=Function!=nullptr;
        if (Function)
            for (TFieldIterator<FProperty> Param(Function);Param && Param->HasAnyPropertyFlags(CPF_Parm);++Param)
                if (!Param->HasAnyPropertyFlags(CPF_OutParm|CPF_ReturnParm)) NoInputs=false;
        if (NoInputs)
        {
            FStructOnScope Arguments(Function);
            NativeSendWidget->ProcessEvent(Function,Arguments.GetStructMemory());
            ++NativeSendUiTransitions; NativeSendLastAction=GetWorld()->GetTimeSeconds();
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("FactoryOutpost/native-send-ui.png"),true,false);
        }
        else Report->SetStringField(TEXT("nativeSendWidgetError"),TEXT("Native transition signature requires inspection."));
    }
    Report->SetNumberField(TEXT("nativeSendUiTransitions"),NativeSendUiTransitions);
}
