#pragma once
#include "OutpostProviderRegistry.h"

namespace OutpostPolicy
{
bool SafeId(FName Id);
bool ParseSettings(const FString& Text,UOutpostProfileAsset& Asset,FString& Error);
bool LoadSettings(UOutpostProfileAsset& Asset,FString& Error);
}
