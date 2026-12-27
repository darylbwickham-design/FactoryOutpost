#include "OutpostWorldSubsystem.h"
#include "OutpostWorldState.h"
#include "Blueprint/UserWidget.h"
#include "Components/PanelWidget.h"
#include "Engine/World.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "TimerManager.h"
#include "UObject/UObjectHash.h"

namespace
{
constexpr const TCHAR* ActiveContainerPath=TEXT("/Game/FactoryGame/Interface/UI/InGame/ShoppingList/Widget_ActiveSchematicContainer.Widget_ActiveSchematicContainer_C");
constexpr const TCHAR* ActiveCostPath=TEXT("/Game/FactoryGame/Interface/UI/InGame/ShoppingList/Widget_ActiveSchematicCost.Widget_ActiveSchematicCost_C");

void RetireCostRow(UWorld& World,UUserWidget& Row)
{
    // Only this native active-milestone ingredient row is being retired.
    auto& Timers=World.GetTimerManager();
    if (const auto* Handle=FindFProperty<FStructProperty>(Row.GetClass(),TEXT("mUpdateHandle"));
        Handle && Handle->Struct==FTimerHandle::StaticStruct())
        Timers.ClearTimer(*Handle->ContainerPtrToValuePtr<FTimerHandle>(&Row));
    Timers.ClearAllTimersForObject(&Row);
    Row.RemoveFromParent();
}
}

void UOutpostWorldSubsystem::BindMilestoneHud()
{
    auto* W=GetWorld();
    if (!W || W->bIsTearingDown) return;
    const auto* State=AOutpostWorldState::Get(this);
    if (!State || !State->SupportsWorldPlan()) return;
    auto* Manager=AFGSchematicManager::Get(W);
    if (!Manager) return;
    if (HudManager.Get()!=Manager)
    {
        if (auto* Old=HudManager.Get())
            Old->mOnActiveSchematicChanged.RemoveDynamic(this,&UOutpostWorldSubsystem::ActiveMilestoneChanged);
        HudManager=Manager;
        Manager->mOnActiveSchematicChanged.AddUniqueDynamic(this,&UOutpostWorldSubsystem::ActiveMilestoneChanged);
        HudContainer.Reset();
    }
    if (!HudContainer.IsValid() || !HudContainer->GetCachedWidget().IsValid()) RefreshMilestoneHud();
}

void UOutpostWorldSubsystem::ReleaseMilestoneHud()
{
    if (auto* Manager=HudManager.Get())
        Manager->mOnActiveSchematicChanged.RemoveDynamic(this,&UOutpostWorldSubsystem::ActiveMilestoneChanged);
    if (auto* W=GetWorld())
    {
        W->GetTimerManager().ClearTimer(HudBindTimer);
        W->GetTimerManager().ClearTimer(HudDeferred);
    }
    HudManager.Reset();
    HudContainer.Reset();
}

void UOutpostWorldSubsystem::ActiveMilestoneChanged(TSubclassOf<UFGSchematic> ActiveSchematic)
{
    if (!GetWorld() || GetWorld()->bIsTearingDown) return;
    auto& Timers=GetWorld()->GetTimerManager();
    Timers.ClearTimer(HudDeferred);
    // Allow all native listeners to finish first. A rapid reselection uses
    // the live manager state, never the stale argument from a prior delegate.
    HudDeferred=Timers.SetTimerForNextTick(this,&UOutpostWorldSubsystem::RefreshMilestoneHud);
}

void UOutpostWorldSubsystem::RefreshMilestoneHud()
{
    auto* W=GetWorld();
    auto* Manager=HudManager.Get();
    if (!W || W->bIsTearingDown || !Manager) return;
    auto* RowClass=FindObject<UClass>(nullptr,ActiveCostPath);
    auto* ContainerClass=FindObject<UClass>(nullptr,ActiveContainerPath);
    if (!RowClass || !ContainerClass) return;
    const auto* BoxField=FindFProperty<FObjectPropertyBase>(ContainerClass,TEXT("mSchematicCostBox"));
    const auto* Cached=FindFProperty<FClassProperty>(ContainerClass,TEXT("mCachedActiveSchematic"));
    if (!BoxField || !Cached || !Cached->MetaClass->IsChildOf(UFGSchematic::StaticClass())) return;
    const auto Active=Manager->GetActiveSchematic();
    const int32 Costs=Active?UFGSchematic::GetCost(Active).Num():0;
    TArray<UObject*> Containers;
    GetObjectsOfClass(ContainerClass,Containers,false);
    for (auto* Obj:Containers)
    {
        auto* Panel=Cast<UUserWidget>(Obj);
        if (!IsValid(Panel) || Panel->GetWorld()!=W || !Panel->GetOwningLocalPlayer()) continue;
        auto* Box=Cast<UPanelWidget>(BoxField->GetObjectPropertyValue_InContainer(Panel));
        if (!Box) continue;
        HudContainer=Panel;
        int32 RowIndex=0;
        TArray<UUserWidget*> Stale;
        for (int32 I=0;I<Box->GetChildrenCount();++I)
            if (auto* Row=Cast<UUserWidget>(Box->GetChildAt(I)); Row && Row->GetClass()==RowClass)
            {
                const auto* Index=FindFProperty<FIntProperty>(RowClass,TEXT("mIngredientIndex"));
                const int32 N=Index?Index->GetPropertyValue_InContainer(Row):RowIndex;
                if (N<0 || N>=Costs || RowIndex>=Costs) Stale.Add(Row);
                ++RowIndex;
            }
        for (auto* Row:Stale) RetireCostRow(*W,*Row);
        if (!Active) Cached->SetObjectPropertyValue_InContainer(Panel,nullptr);
        else if (RowIndex-Stale.Num()!=Costs || Cached->GetObjectPropertyValue_InContainer(Panel)!=Active.Get())
        {
            auto* Match=Panel->FindFunction(TEXT("MatchWidgetWithSchematicCost"));
            if (Match && Match->NumParms==0)
            {
                Cached->SetObjectPropertyValue_InContainer(Panel,Active.Get());
                Panel->ProcessEvent(Match,nullptr);
            }
        }
        if (!Stale.IsEmpty()) UE_LOG(LogTemp,Display,TEXT("Outpost retired %d stale active milestone rows, %d valid costs."),Stale.Num(),Costs);
    }
    // Native removal may have detached rows before the callback without
    // retiring their recurring timer. Never walk or clear the shopping list.
    TArray<UObject*> Rows;
    GetObjectsOfClass(RowClass,Rows,false);
    for (auto* Obj:Rows)
        if (auto* Row=Cast<UUserWidget>(Obj); IsValid(Row) && Row->GetWorld()==W && !Row->GetParent() && !Row->IsInViewport())
            RetireCostRow(*W,*Row);
}
