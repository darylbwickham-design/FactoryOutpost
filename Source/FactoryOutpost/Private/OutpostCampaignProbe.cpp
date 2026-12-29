#include "OutpostWorldSubsystem.h"
#include "OutpostWorldState.h"
#include "FGGamePhaseManager.h"
#include "FGGamePhase.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildableSpaceElevator.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "UObject/StructOnScope.h"
#include "Dom/JsonObject.h"
#include "UnrealClient.h"

bool UOutpostWorldSubsystem::CaptureCampaign(AFGBuildableSpaceElevator* Elevator,TSharedRef<FJsonObject> Report)
{
    auto* World=GetWorld();
    auto* Phases=AFGGamePhaseManager::Get(World);
    const auto Publish=[&](bool Pending)
    {
        Report->SetArrayField(TEXT("campaignHistory"),CampaignHistory);
        Report->SetNumberField(TEXT("campaignShipments"),CampaignHistory.Num());
        Report->SetBoolField(TEXT("campaignEndingOpened"),CampaignEndingOpened);
        return Pending;
    };
    if (!Phases || !Elevator) return Publish(false);
    if (CampaignStartedAt==0.f) CampaignStartedAt=World->GetTimeSeconds();
    if (World->GetTimeSeconds()-CampaignStartedAt>1200.f)
    { Report->SetBoolField(TEXT("campaignTimedOut"),true); return Publish(false); }
    if (Phases->GetGameIsCompleted())
    {
        Report->SetBoolField(TEXT("campaignCompleted"),true);
        bool Valid=CampaignEndingOpened && CampaignHistory.Num()==5 && !Phases->GetTargetGamePhase();
        TSet<FString> Seen;
        double Previous=0;
        for (int32 I=0;I<CampaignHistory.Num();++I)
        {
            const auto Row=CampaignHistory[I]->AsObject();
            const FString Phase=Row->GetStringField(TEXT("phase"));
            double Serial=0;
            bool Paid=false;
            Valid &= !Seen.Contains(Phase) && Row->TryGetNumberField(TEXT("commitSerial"),Serial) &&
                Serial==Previous+1 && (I==4 || (Row->TryGetBoolField(TEXT("nextBillPaid"),Paid) && Paid));
            Seen.Add(Phase);
            Previous=Serial;
        }
        Report->SetBoolField(TEXT("campaignChecksPassed"),Valid);
        return Publish(false);
    }
    const FString Current=GetPathNameSafe(Phases->GetCurrentGamePhase());
    if (!SendFixtureRequested || Current!=SendTarget)
        return Publish(!SendFixtureRequested || World->GetTimeSeconds()-SendStartedAt<180.f);
    if (CampaignLastPhase!=Current)
    {
        auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("phase"),Current);
        if (const auto* State=AOutpostWorldState::Get(this))
            Row->SetNumberField(TEXT("commitSerial"),double(State->GetCommitSerial()));
        CampaignHistory.Add(MakeShared<FJsonValueObject>(Row)); CampaignLastPhase=Current;
    }
    TArray<FRemainingPhaseCost> Due;
    Phases->GetRemainingPhaseCosts(Due);
    if (CampaignHistory.Num()<5 && !Due.IsEmpty())
    {
        auto* Controller=World->GetFirstPlayerController();
        auto* Player=Controller?Cast<AFGCharacterPlayer>(Controller->GetPawn()):nullptr;
        auto* Inventory=Player?Player->GetInventory():nullptr;
        if (!Inventory) return Publish(false);
        int64 Offered=0;
        bool Paid=true;
        for (const auto& Cost:Due)
        {
            int32 Remaining=Cost.RemainingCost;
            for (int32 Attempt=0;Remaining>0 && Attempt<10000;++Attempt)
            {
                const int32 Amount=FMath::Min(50,Remaining);
                const int32 Before=Inventory->GetNumItems(Cost.ItemClass);
                if (Inventory->AddStack(FInventoryStack(Amount,Cost.ItemClass),true)!=Amount) {Paid=false;break;}
                Elevator->PayOffFromInventory(Inventory,Inventory->FindFirstIndexWithItemType(Cost.ItemClass));
                const int32 After=Inventory->GetNumItems(Cost.ItemClass);
                const int32 Debited=Before+Amount-After;
                if (Debited<=0 || Debited>Remaining) {Paid=false;break;}
                Remaining-=Debited; Offered+=Debited;
            }
            Paid &= Remaining==0;
        }
        TArray<FRemainingPhaseCost> After;
        Phases->GetRemainingPhaseCosts(After);
        for (const auto& Cost:After) Paid &= Cost.RemainingCost==0;
        auto Row=CampaignHistory.Last()->AsObject();
        Row->SetBoolField(TEXT("nextBillPaid"),Paid); Row->SetNumberField(TEXT("nextBillCredited"),double(Offered));
        if (!Paid) return Publish(false);
        if (!Phases->GetTargetGamePhase())
        { Report->SetBoolField(TEXT("campaignChecksPassed"),false); return Publish(false); }
        SendTarget=GetPathNameSafe(Phases->GetTargetGamePhase()); SendStartedAt=World->GetTimeSeconds();
        NativeSendUiTransitions=0; NativeSendLastAction=World->GetTimeSeconds();
        return Publish(true);
    }
    if (CampaignHistory.Num()>=5 && NativeSendWidget)
    {
        if (!CampaignEndingOpened)
        {
            auto* Function=NativeSendWidget->FindFunction(TEXT("LaunchProjectAssembly"));
            if (Function && Function->NumParms==0)
            {
                NativeSendWidget->ProcessEvent(Function,nullptr); CampaignEndingOpened=true;
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("FactoryOutpost/native-ending-ui.png"),true,false);
            }
        }
        auto* Class=LoadClass<UUserWidget>(nullptr,TEXT("/Game/FactoryGame/Buildable/Factory/SpaceElevator/UI/PA_Launch/BPW_ProjectAssemblyLaunch.BPW_ProjectAssemblyLaunch_C"));
        TArray<UUserWidget*> Widgets;
        if (Class) UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this,Widgets,Class,false);
        Report->SetNumberField(TEXT("nativeEndingWidgetCount"),Widgets.Num());
        TArray<TSharedPtr<FJsonValue>> Functions;
        if (!Widgets.IsEmpty())
            for (TFieldIterator<UFunction> It(Class,EFieldIteratorFlags::ExcludeSuper);It;++It)
            {
                FString Signature=It->GetName();
                for (TFieldIterator<FProperty> Param(*It);Param && Param->HasAnyPropertyFlags(CPF_Parm);++Param)
                    Signature+=TEXT(" ")+Param->GetCPPType()+TEXT(" ")+Param->GetName();
                Functions.Add(MakeShared<FJsonValueString>(Signature));
            }
        Report->SetArrayField(TEXT("nativeEndingFunctions"),Functions);
    }
    return Publish(true);
}
