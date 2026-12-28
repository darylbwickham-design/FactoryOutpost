#pragma once
#include "OutpostProvider.h"
namespace OutpostPolicy
{
bool Owns(FName Plugin,FName Id);
bool InPlugin(const UObject& Asset,FName Plugin);
bool Hardware(EOutpostField Field);
bool SeedConstructionBill(bool Hub,FOutpostConstructionBill& Bill);
bool Write(UOutpostProfile& Profile,const FOutpostChange& Edit,TSet<FString>& Writes,FString& Error);
bool ValidateDelivery(const UOutpostProvider* Policy,const UOutpostProfile& Progression,
    bool Manual,const TArray<FName>& Completed,FString& Error);
bool ResolveDefinition(UOutpostProvider& D,FString& Hash,FString& Error,
    const TMap<FName,FName>* OrderOwners=nullptr,TSet<FString>* Recorded=nullptr);
bool ValidateTrack(const UOutpostProvider& D,const FFactoryResolvedPlan& Plan,FString& Error,
    const TSet<FName>* ActiveIds=nullptr);
}
