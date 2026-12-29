#include "OutpostRegistrySettings.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Resources/FGItemDescriptor.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace OutpostPolicy
{
bool SafeId(FName Id)
{
    const FString Text=Id.ToString();
    if (Id.IsNone() || Text.Len()>128 || Text.StartsWith(TEXT(".")) ||
        Text.EndsWith(TEXT(".")) || Text.Contains(TEXT(".."))) return false;
    for (TCHAR C:Text)
        if (!FChar::IsAlnum(C) && C!='_' && C!='.' && C!='-') return false;
    return true;
}

bool ParseSettings(const FString& Text,UOutpostProfileAsset& Asset,FString& Error)
{
    TSharedPtr<FJsonObject> Data;
    FString Profile;
    double Schema=0,Revision=0;
    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    const auto Number=[](const FJsonObject& Object,const TCHAR* Field,double& Out)
    {
        return Object.HasTypedField<EJson::Number>(Field) && Object.TryGetNumberField(Field,Out) && FMath::IsFinite(Out);
    };
    if (Text.Len()>65536 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Data) || !Data ||
        Data->Values.Num()!=4 || !Number(*Data,TEXT("schema"),Schema) || Schema!=1 ||
        !Number(*Data,TEXT("revision"),Revision) || Revision!=Asset.ContentRevision ||
        !Data->TryGetStringField(TEXT("profile"),Profile) ||
        !Profile.Equals(Asset.ProfileId.ToString(),ESearchCase::IgnoreCase) ||
        !Data->TryGetArrayField(TEXT("edits"),Rows) || !Rows || Rows->IsEmpty() || Rows->Num()>256)
    { Error=TEXT("Expected Outpost schema 1, matching profile, revision and 1-256 edits."); return false; }

    TArray<FOutpostChange> Parsed;
    for (const auto& Value:*Rows)
    {
        const TSharedPtr<FJsonObject>* Row=nullptr;
        FString Op,Field,Target,Item;
        double Amount=0;
        if (!Value || !Value->TryGetObject(Row) || !Row || !Row->IsValid() ||
            !(*Row)->TryGetStringField(TEXT("op"),Op) || Op!=TEXT("replace") ||
            !(*Row)->TryGetStringField(TEXT("field"),Field) || Field.Len()>32 ||
            !(*Row)->TryGetStringField(TEXT("target"),Target) || Target.IsEmpty() || Target.Len()>=NAME_SIZE ||
            !Number(**Row,TEXT("value"),Amount) || Amount<0 || Amount>MAX_int32 || double(int32(Amount))!=Amount)
        { Error=TEXT("Expected replace, field, target and integer value."); return false; }
        auto& Edit=Parsed.AddDefaulted_GetRef();
        const auto* Fields=StaticEnum<EOutpostField>();
        const auto Index=Fields->GetValueByNameString(Field);
        if (Index<0 || Index>int64(EOutpostField::ConstructionAmount) || Fields->GetNameStringByValue(Index)!=Field)
        { Error=TEXT("Unknown Outpost setting ")+Field; return false; }
        Edit.Field=EOutpostField(Index);
        Edit.Value=int32(Amount);
        Edit.Target=FName(*Target);
        const bool Cost=Edit.Field==EOutpostField::OrderAmount || Edit.Field==EOutpostField::NativeAmount ||
            Edit.Field==EOutpostField::ConstructionAmount;
        if ((*Row)->Values.Num()!=(Cost?5:4) ||
            (Cost && (!(*Row)->TryGetStringField(TEXT("item"),Item) || !Item.StartsWith(TEXT("/")) ||
            !Item.Contains(TEXT(".")) || Item.Contains(TEXT("..")) || Item.Len()>=NAME_SIZE)))
        { Error=TEXT("Only amount edits require the item descriptor class path."); return false; }
        if (Cost) Edit.Item=TSoftClassPtr<UFGItemDescriptor>(FSoftObjectPath(Item));
    }
    Asset.Settings.Append(MoveTemp(Parsed));
    return true;
}

bool LoadSettings(UOutpostProfileAsset& Asset,FString& Error)
{
    const auto Plugin=IPluginManager::Get().FindEnabledPlugin(Asset.Plugin.ToString());
    if (!Plugin || !SafeId(Asset.ProfileId)) { Error=TEXT("Invalid Outpost settings owner or filename."); return false; }
    const FString Path=Plugin->GetContentDir()/TEXT("Outpost/Profiles")/(Asset.ProfileId.ToString()+TEXT(".json"));
    FString Json;
    const int64 Size=IFileManager::Get().FileSize(*Path);
    if (Size<0)
    {
        Error=TEXT("Outpost settings file not mounted. Check the plugin content path and the pak's matching .utoc and .ucas files: ")+Path;
        return false;
    }
    if (Size<1 || Size>65536)
    { Error=TEXT("Outpost settings file must contain 1 to 65536 bytes: ")+Path; return false; }
    if (!FFileHelper::LoadFileToString(Json,*Path))
    { Error=TEXT("Could not read mounted Outpost settings file ")+Path; return false; }
    return ParseSettings(Json,Asset,Error);
}
}
