#include "CoreMinimal.h"
#include "Misc/CoreDelegates.h"
#include "HAL/PlatformStackWalk.h"
#include "Misc/FileHelper.h"
#include "Async/Async.h"
#include "Engine/World.h"
#include <atomic>
#include "Windows/WindowsHWrapper.h"
namespace OutpostQADiagnostic
{
static std::atomic<uint64> TickCount{0};
static std::atomic<bool> Done{false};
void Pulse()
{
    if(TickCount.fetch_add(1)!=0) return;
    if(!FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()).Contains(TEXT("HWPlayQA/Diagnostic/"))) return;
    const FString Path=FPaths::ProjectSavedDir()/TEXT("qa-pulse.txt");
    const uint32 Id=FPlatformTLS::GetCurrentThreadId();
    FCoreDelegates::OnPreExit.AddLambda([](){Done.store(true);});
    (void)Async(EAsyncExecution::Thread,[Path,Id](){
        uint64 Old=0;
        int32 Stuck=0;
        for(int32 N=1; N<=180 && !Done.load();++N)
        {
            FPlatformProcess::Sleep(2.f);
            if (Done.load()) return;
            const uint64 New=TickCount.load();
            Stuck=New==Old?Stuck+1:0;
            Old=New;
            FString Text=FString::Printf(TEXT("%s tick %llu, stale seconds %d\n"),*FDateTime::UtcNow().ToString(),New,Stuck*2);
            FFileHelper::SaveStringToFile(Text,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
            if(Stuck==8 || Stuck==25)
            {
                uint64 Trace[54]={};
                const uint32 Depth=FPlatformStackWalk::CaptureThreadStackBackTrace(Id,Trace,54);
                Text=FString::Printf(TEXT("Sampled %u frames\n"),Depth);
                for(uint32 I=0;I<Depth && I<54;++I) {
                    HMODULE Image=nullptr;
                    if(::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(Trace[I]),&Image)) {
                        TCHAR Name[512]={};
                        ::GetModuleFileNameW(Image,Name,512);
                        Text+=FString::Printf(TEXT("%s + 0x%llX\n"),*FPaths::GetCleanFilename(Name),Trace[I]-reinterpret_cast<uint64>(Image));
                    }
                }
                FFileHelper::SaveStringToFile(Text,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
            }
        }
    });
}
static FDelegateHandle Handle=FCoreDelegates::OnBeginFrame.AddStatic(&Pulse);
}