#pragma once
#include "OutpostSettlement.h"
class UOutpostHullComponent;
struct FOutpostHullBox
{
    FVector Centre, Half;
    double Yaw;
};
struct FOutpostShell
{
    static TArray<FOutpostHullBox> Geometry(int32 Pose);
    static bool Clear(AActor& Owner,int32 Pose,int32 Previous,FString& Reason,bool bCommit=false);
    void Sync(AActor& Owner,const FOutpostSettlement& Settlement);
    int64 LastNotice=INDEX_NONE;
    int32 MarkedPending=INDEX_NONE;
    TWeakObjectPtr<class UInstancedStaticMeshComponent> RetainedSurfaces;
    void Retire();
    int32 Built=INDEX_NONE;
    TWeakObjectPtr<UOutpostHullComponent> Bodies[4];
};

// Called only for permanent installations, never previews, pulses or return clips.
bool OutpostSettle(AActor& Owner,FOutpostSettlement& State,int32 Target);
