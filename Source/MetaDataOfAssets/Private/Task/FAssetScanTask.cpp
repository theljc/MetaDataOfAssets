// Copyright 2026 ljc. All rights reserved.

#include "MetaDataOfAssets/Public/Task/FAssetScanTask.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Editor.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Global/MetaDataOfAssetsGlobal.h"
#include "Log/MetaDataOfAssetsLogChannel.h"
#include "Manager/EUSS_MetaDataManager.h"
#include "Task/SProgressBarNotification_ScanAsset.h"
#include "Manager/EUSS_WidgetManager.h"


FAssetSyncTask::FAssetSyncTask(const FAssetTaskRequest& InRequest, const int32 InBatchSize)
: Request(InRequest)
, BatchSize(FMath::Max(1, InBatchSize))
{
}

void FAssetSyncTask::Start()
{
    // 创建一个强引用，防止执行时被释放
    // 局部变量，出函数后释放
    TSharedRef<FAssetSyncTask> KeepAlive = AsShared();
    
    if (bFinished) return;
    
    Assets = Request.Assets;
    DeduplicateAssets(Assets);
    
    if (Request.Operation == EAssetTaskOperation::None
        || Assets.IsEmpty())
    {
        Finish(false);
        return;
    }
    
    UEUSS_WidgetManager* WidgetManager = MetaDataOfAssetsGlobal::GetWidgetManagerSafe();
    
    if (!WidgetManager)
    {
        Finish(false);
        return;
    }

    WidgetManager->OnTaskStart();
    
    FText InitialText = FText();
    switch (Request.Operation)
    {
    case EAssetTaskOperation::LoadOnly:
        InitialText = NSLOCTEXT("MetaDataOfAssets", "LoadingAssetProgress", "Loading Assets");
        break;
    case EAssetTaskOperation::SyncAsset:
        InitialText = NSLOCTEXT("MetaDataOfAssets", "SyncingAssetProgress", "Syncing Assets");
        break;
    case EAssetTaskOperation::None:
    default:
        InitialText = NSLOCTEXT("MetaDataOfAssets", "ErrorAction", "Error Action");
        break;
    }
    
    // 进度条控件
    ProgressWidget = SNew(SProgressBarNotification_ScanAsset)
        .ProgressText(InitialText);
    
    // 创建通知信息
    FNotificationInfo Info(ProgressWidget);
    Info.bFireAndForget = false;
    Info.bAllowThrottleWhenFrameRateIsLow = false;
    Info.ExpireDuration = 0.0f;

    // 添加通知
    ProgressNotification = FSlateNotificationManager::Get().AddNotification(Info);
    
    TaskTickHandle = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateSP(
            AsShared(),
            &FAssetSyncTask::TaskTick
        ),
        0.0f
    );
    
    if (!TaskTickHandle.IsValid())
    {
        Finish(false);
        return;
    }

    RequestNextBatch();
    
    
    // TWeakPtr<FAssetSyncTask> WeakTask = AsShared();
    // // 加载资产
    // FStreamableManager& Streamable = UAssetManager::Get().GetStreamableManager();
    // StreamableHandle = Streamable.RequestAsyncLoad(
    //     LoadedItems,
    //     FStreamableDelegate::CreateLambda([WeakTask]()
    //     {
    //         if (TSharedPtr<FAssetSyncTask> Task = WeakTask.Pin())
    //         {
    //             // 加载完成后的回调
    //             Task->OnLoadComplete();
    //         }
    //     })
    // );
    //
    // if (!StreamableHandle.IsValid())
    // {
    //     Finish(false);
    // }
    
}

void FAssetSyncTask::Finish(const bool bSuccess)
{
    TSharedRef<FAssetSyncTask> KeepAlive = AsShared();
    
    if (bFinished) return;
    bFinished = true;
    
    if (TaskTickHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(TaskTickHandle);
        TaskTickHandle.Reset();
    }
    
    if (StreamableHandle.IsValid())
    {
        StreamableHandle->CancelHandle();
        StreamableHandle.Reset();
    }

    // Release all transient UObject references from the current batch.
    CurrentBatch.Reset();
    CurrentBatchObjects.Reset();
    CurrentBatchLoadedObjects.Reset();
    Assets.Reset();
    
    // 关闭通知
    if (ProgressNotification.IsValid())
    {
        ProgressNotification->ExpireAndFadeout();
        ProgressNotification.Reset();
    }

    ProgressWidget.Reset();

    UEUSS_MetaDataManager* MetaDataManager = MetaDataOfAssetsGlobal::GetMetaDataManagerSafe();
    UEUSS_WidgetManager* WidgetManager = MetaDataOfAssetsGlobal::GetWidgetManagerSafe();
    if (MetaDataManager)
    {
        MetaDataManager->OnTaskFinished(this);
    }
    if (WidgetManager)
    {
        WidgetManager->OnTaskFinished();
    }
    
    FOnAssetTaskFinished FinishedDelegate = MoveTemp(OnFinished);
    OnBatchProcessed.Unbind();
    OnFinished.Unbind();

    if (bSuccess)
    {
        UE_LOG(
            LogMetaDataOfAssets,
            Log,
            TEXT("[%hs] 资产任务完成: 成功 %d, 失败 %d, 总数 %d"),
            __FUNCTION__,
            SucceededAssetCount,
            FailedAssetCount,
            ProcessedAssetCount
        );
    }
    else
    {
        UE_LOG(
            LogMetaDataOfAssets,
            Warning,
            TEXT("[%hs] 资产任务已取消或失败"),
            __FUNCTION__
        );
    }

    FinishedDelegate.ExecuteIfBound(
        bSuccess,
        SucceededAssetCount,
        FailedAssetCount
    );
}

void FAssetSyncTask::RequestNextBatch()
{
    if (bFinished) return;

    const TArray<FAssetData>& AssetList = Assets;
    const int32 StartIndex = NextAssetIndex;

    if (StartIndex >= AssetList.Num())
    {
		UpdateProgress();
        Finish(true);
        return;
    }

    const int32 EndIndex =
        FMath::Min(StartIndex + BatchSize, AssetList.Num());

    CurrentBatch.Reset();
    CurrentBatchObjects.Reset();
    CurrentBatchLoadedObjects.Reset();
    CurrentBatchIndex = 0;
    bBatchLoaded = false;
    StreamableHandle.Reset();

    TArray<FSoftObjectPath> BatchPaths;
    BatchPaths.Reserve(EndIndex - StartIndex);
    TSet<FSoftObjectPath> UniquePaths;
    for (int32 Index = StartIndex; Index < EndIndex; ++Index)
    {
        CurrentBatch.Add(AssetList[Index]);
        const FSoftObjectPath Path =
            AssetList[Index].GetSoftObjectPath();
        if (Path.IsValid() && !UniquePaths.Contains(Path))
        {
            UniquePaths.Add(Path);
            BatchPaths.Add(Path);
        }
    }
    
    if (BatchPaths.IsEmpty())
    {
        bBatchLoaded = true;
        return;
    }

    FStreamableManager& Streamable =
        UAssetManager::Get().GetStreamableManager();

    TWeakPtr<FAssetSyncTask> WeakTask = AsShared();
    StreamableHandle = Streamable.RequestAsyncLoad(
        BatchPaths,
        FStreamableDelegate::CreateLambda(
            [WeakTask]()
            {
                if (TSharedPtr<FAssetSyncTask> Task = WeakTask.Pin())
                {
                    Task->OnBatchLoadComplete();
                }
            }
        )
    );

    if (!StreamableHandle.IsValid())
    {
        bBatchLoaded = true;
        return;
    }
}

void FAssetSyncTask::OnBatchLoadComplete()
{
    if (bFinished) return;

    CurrentBatchLoadedObjects.Reset();
    if (StreamableHandle.IsValid())
    {
        TArray<UObject*> LoadedObjects;
        StreamableHandle->GetLoadedAssets(LoadedObjects);
        CurrentBatchLoadedObjects.Reserve(LoadedObjects.Num());

        for (UObject* LoadedObject : LoadedObjects)
        {
            if (!IsValid(LoadedObject))
            {
                continue;
            }

            const FSoftObjectPath LoadedPath(LoadedObject);
            if (LoadedPath.IsValid())
            {
                CurrentBatchLoadedObjects.Add(LoadedPath, LoadedObject);
            }
        }
    }

    bBatchLoaded = true;
}

bool FAssetSyncTask::TaskTick(float DeltaTime)
{
    if (bFinished) return false;

    if (!bBatchLoaded) return true;

	ProcessCurrentBatch();
    
    if (!bFinished)
    {
        UpdateProgress();
    }
    
    return !bFinished;
}

void FAssetSyncTask::ProcessCurrentBatch()
{
    const double Deadline =
        FPlatformTime::Seconds() + TimeBudgetSeconds;

    while (CurrentBatchIndex < CurrentBatch.Num())
    {
        const FAssetData& AssetData =
            CurrentBatch[CurrentBatchIndex];
        UObject* LoadedAsset =
            CurrentBatchLoadedObjects.FindRef(
                AssetData.GetSoftObjectPath()
            );

        if (IsValid(LoadedAsset) && ProcessLoadedAsset(LoadedAsset))
        {
            ++SucceededAssetCount;
            CurrentBatchObjects.Add(LoadedAsset);
        }
        else
        {
            ++FailedAssetCount;
            UE_LOG(
                LogMetaDataOfAssets,
                Warning,
                TEXT("[%hs] 无法加载或处理资产: %s"),
                __FUNCTION__,
                *AssetData.GetSoftObjectPath().ToString()
            );
        }

        ++CurrentBatchIndex;
        ++ProcessedAssetCount;

        if (FPlatformTime::Seconds() >= Deadline)
        {
            break;
        }
    }

    if (CurrentBatchIndex < CurrentBatch.Num())
    {
        return;
    }

    NextAssetIndex += CurrentBatch.Num();
    OnBatchProcessed.ExecuteIfBound(
        CurrentBatchObjects,
        ProcessedAssetCount,
        Assets.Num()
    );

    CurrentBatch.Reset();
    CurrentBatchObjects.Reset();
    CurrentBatchLoadedObjects.Reset();
    CurrentBatchIndex = 0;
    StreamableHandle.Reset();
    bBatchLoaded = false;

    if (NextAssetIndex >= Assets.Num())
    {
		UpdateProgress();
        Finish(true);
    }
    else
    {
        RequestNextBatch();
    }
}

bool FAssetSyncTask::ProcessLoadedAsset(UObject* LoadedAsset)
{
    if (!IsValid(LoadedAsset)) return false;
    
    switch (Request.Operation)
    {
    case EAssetTaskOperation::LoadOnly:
        return true;
        
    case EAssetTaskOperation::SyncAsset:
    {
            
        UEUSS_MetaDataManager* MetaDataManager = MetaDataOfAssetsGlobal::GetMetaDataManagerSafe();
        if (!MetaDataManager) return false;
        
        MetaDataManager->SyncAsset(LoadedAsset);
        return true;
    }
    
	case EAssetTaskOperation::None:
    default:
        return false;
    }
}

void FAssetSyncTask::DeduplicateAssets(TArray<FAssetData>& InOutAssets)
{
    TArray<FAssetData> UniqueAssets;
    UniqueAssets.Reserve(InOutAssets.Num());

    TSet<FSoftObjectPath> SeenPaths;
    SeenPaths.Reserve(InOutAssets.Num());

    for (const FAssetData& AssetData : InOutAssets)
    {
        const FSoftObjectPath AssetPath = AssetData.GetSoftObjectPath();
        if (!AssetPath.IsValid())
        {
            continue;
        }

        bool bAlreadyExists = false;
        SeenPaths.Add(AssetPath, &bAlreadyExists);
        if (!bAlreadyExists)
        {
            UniqueAssets.Add(AssetData);
        }
    }

    InOutAssets = MoveTemp(UniqueAssets);
}

void FAssetSyncTask::UpdateProgress()
{
    if (!ProgressWidget.IsValid() || Assets.IsEmpty()) return;

    const float Progress =
        static_cast<float>(ProcessedAssetCount) / static_cast<float>(Assets.Num());

    ProgressWidget->SetProgressPercent(
        FMath::Clamp(Progress, 0.0f, 1.0f)
    );
}

// void FAssetSyncTask::OnLoadComplete()
// {
//     /** 资产加载完成后，开始同步资产 */
//     if (bFinished || Phase != EPhase::Loading) return;
//     
//     Phase = EPhase::Syncing;
//
//     if (ProgressWidget.IsValid())
//     {
//         ProgressWidget->SetProgressText(
//             NSLOCTEXT("AssetSyncTask", "SyncingAssetProgress", "Syncing Assets"));
//         ProgressWidget->SetProgressPercent(0.0f);
//     }
//
//     // 每帧同步资产
//     TaskTickHandle = FTSTicker::GetCoreTicker().AddTicker(
//         FTickerDelegate::CreateSP(AsShared(), &FAssetSyncTask::SyncTick),
//         0.0f
//     );
//
//     if (!TaskTickHandle.IsValid())
//     {
//         Finish(false);
//     }
// }
//
// bool FAssetSyncTask::SyncTick(float DeltaTime)
// {
//     if (bFinished || Phase != EPhase::Syncing) return false;
//
//     UEUSS_MetaDataManager* MetaDataManager = MetaDataOfAssetsGlobal::GetMetaDataManagerSafe();
//     if (!MetaDataManager)
//     {
//         Finish(false);
//         return false;
//     }
//
//     // 记录当前时间戳 + 预算时间
//     const double SyncDeadline = FPlatformTime::Seconds() + TimeBudgetSeconds;
//     // 当前帧已处理的资产数量
//     int32 ProcessedThisTick = 0;
//
//     while (NextSyncIndex < Assets.Num() && ProcessedThisTick < SyncBatchSize)
//     {
//         FAssetData& AssetData = Assets[NextSyncIndex];
//         // 已经加载过资产，GetAsset 不会再次加载
//         UObject* Asset = AssetData.GetAsset();
//
//         if (IsValid(Asset))
//         {
//             // 同步资产
//             MetaDataManager->SyncAsset(Asset);
//             ++SucceededAssetCount;
//         }
//         else
//         {
//             ++FailedAssetCount;
//             UE_LOG(
//                 LogMetaDataOfAssets,
//                 Warning,
//                 TEXT("[%hs] 无法同步加载失败的资产: %s"),
//                 __FUNCTION__,
//                 *AssetData.GetSoftObjectPath().ToString());
//         }
//
//         ++NextSyncIndex;
//         ++ProcessedThisTick;
//
//         // 判断是否超时
//         if (FPlatformTime::Seconds() >= SyncDeadline)
//         {
//             break;
//         }
//     }
//
//     if (ProgressWidget.IsValid())
//     {
//         // 更新进度条
//         const float SyncProgress = Assets.Num() > 0
//             ? static_cast<float>(NextSyncIndex) / static_cast<float>(Assets.Num())
//             : 1.0f;
//         ProgressWidget->SetProgressPercent(FMath::Clamp(SyncProgress, 0.0f, 1.0f));
//     }
//
//     // 判断是否完成同步
//     if (NextSyncIndex >= Assets.Num())
//     {
//         Finish(true);
//         return false;
//     }
//
//     return true;
// }
