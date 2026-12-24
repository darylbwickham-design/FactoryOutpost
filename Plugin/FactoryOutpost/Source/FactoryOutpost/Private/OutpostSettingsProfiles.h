#pragma once

#include "OutpostProfile.h"
#include "OutpostSettingsProfiles.generated.h"

USTRUCT()
struct FOutpostBuildingSettings
{
    GENERATED_BODY()
    UPROPERTY() TArray<FOutpostFeatureRule> Features;
    UPROPERTY() TArray<FOutpostInputRule> Inputs;
    UPROPERTY() TArray<FOutpostPadRule> Pads;
    UPROPERTY() TArray<FOutpostConstructionBill> ConstructionBills;
};

USTRUCT()
struct FOutpostProgressionSettings
{
    GENERATED_BODY()
    UPROPERTY() TArray<FOutpostTierAssignment> Tiers;
    UPROPERTY() TArray<FOutpostOrder> Orders;
    UPROPERTY() TArray<FOutpostPhaseBill> NativeBills;
};
