#pragma once
#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"
#include "OutpostProfile.h"
#include "Module/GameInstanceModule.h"
#include "Command/ChatCommandInstance.h"
#include "Configuration/ModConfiguration.h"
#include "OutpostSettingsRemoteCall.generated.h"

// Local visual controls. These do not change the saved phase or deliveries.
UCLASS()
class UOutpostPhaseOptions : public UModConfiguration
{
    GENERATED_BODY()
public:
    UOutpostPhaseOptions();
    static void Register(UGameInstance* Instance);
    static bool IsEnabled(UWorld* World);
};


UCLASS()
class UOutpostSettingsRemoteCall : public UFGRemoteCallObject
{
    GENERATED_BODY()
public:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UFUNCTION(Client,Reliable) void ClientOpenSettings();
    UFUNCTION(Client,Reliable) void ClientSettingsResult(const FString& Message);
    UFUNCTION(Server,Reliable) void ServerApplyBuildingRules(const TArray<FOutpostFeatureRule>& Features,const TArray<FOutpostInputRule>& Inputs,float LinkRangeMetres,const FString& PadDefinition);
    UFUNCTION(Server,Reliable) void ServerApplyProgression(const FString& Definition);
    UFUNCTION(Server,Reliable) void ServerSubmitOrder(const FString& OrderId);
private:
    bool CanEditWorld() const;
    UPROPERTY(Replicated) bool NetworkField=false;
};

UCLASS()
class UOutpostGameInstanceModule : public UGameInstanceModule
{
    GENERATED_BODY()
public:
    UOutpostGameInstanceModule();
    void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};

UCLASS()
class AOutpostSettingsCommand : public AChatCommandInstance
{
    GENERATED_BODY()
public:
    AOutpostSettingsCommand();
    virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender,const TArray<FString>& Arguments,const FString& Label) override;
};
