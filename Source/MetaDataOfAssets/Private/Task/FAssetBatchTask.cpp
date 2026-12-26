// Copyright 2026 ljc. All rights reserved.

#include "MetaDataOfAssets/Public/Task/FAssetBatchTask.h"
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


FAssetBatchTask::FAssetBatchTask(const FAssetTaskRequest& InRequest, const int32 InBatchSize)
: Request(InRequest)
, BatchSize(FMath::Max(1, InBatchSize))
{
}

void FAssetBatchTask::Start()
{
    // 创建一个强引用，防止执行时被释放
    // 局部变量，出函数后释放
    TSharedRef<FAssetBatchTask> KeepAlive = AsShared();
    
    if (bFinished) return;
    
    Assets = Request.Assets;
    // 去重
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
            &FAssetBatchTask::TaskTick
        ),
        0.0f
    );
    
    if (!TaskTickHandle.IsValid())
    {
        Finish(false);
        return;
    }

    // 首次请求
    RequestNextBatch();
}

void FAssetBatchTask::Finish(const bool bSuccess)
{
    TSharedRef<FAssetBatchTask> KeepAlive = AsShared();
    
    if (bFinished) return;
    bFinished = true;
    
    /** 任务结束时清理 */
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

    FinishedDelegate.ExecuteIfBound(bSuccess, SucceededAssetCount, FailedAssetCount);
}

void FAssetBatchTask::RequestNextBatch()
{
    if (bFinished) return;

    const TArray<FAssetData>& AssetList = Assets;
    const int32 StartIndex = NextStartIndex;

    if (StartIndex >= AssetList.Num())
    {
		UpdateProgress();
        Finish(true);
        return;
    }

    // 每批次的结束索引
    const int32 EndIndex = FMath::Min(StartIndex + BatchSize, AssetList.Num());

    CurrentBatch.Reset();
    CurrentBatchObjects.Reset();
    CurrentBatchLoadedObjects.Reset();
    CurrentBatchIndex = 0;
    bBatchLoaded = false;
    StreamableHandle.Reset();

    // 保存需要加载的资产路径
    TArray<FSoftObjectPath> BatchPaths;
    BatchPaths.Reserve(EndIndex - StartIndex);
    // 使用集合去重
    TSet<FSoftObjectPath> UniquePaths;
    for (int32 Index = StartIndex; Index < EndIndex; ++Index)
    {
        CurrentBatch.Add(AssetList[Index]);
        const FSoftObjectPath Path = AssetList[Index].GetSoftObjectPath();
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

    // 使用 FStreamableManager 加载资产
    FStreamableManager& Streamable = UAssetManager::Get().GetStreamableManager();

    TWeakPtr<FAssetBatchTask> WeakTask = AsShared();
    StreamableHandle = Streamable.RequestAsyncLoad(
        BatchPaths,
        FStreamableDelegate::CreateLambda(
            [WeakTask]()
            {
                if (TSharedPtr<FAssetBatchTask> Task = WeakTask.Pin())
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

void FAssetBatchTask::OnBatchLoadComplete()
{
    if (bFinished) return;

    CurrentBatchLoadedObjects.Reset();
    if (StreamableHandle.IsValid())
    {
        TArray<UObject*> LoadedObjects;
        // 获得加载的资产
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

    // 标记当前批次加载完成
    bBatchLoaded = true;
}

bool FAssetBatchTask::TaskTick(float DeltaTime)
{
    if (bFinished) return false;

    // 只有每批次加载完成时才处理
    if (!bBatchLoaded) return true;

    // 处理当前批次
	ProcessCurrentBatch();
    
    if (!bFinished)
    {
        // 更新进度条
        UpdateProgress();
    }
    
    return !bFinished;
}

void FAssetBatchTask::ProcessCurrentBatch()
{
    const double Deadline = FPlatformTime::Seconds() + TimeBudgetSeconds;

    while (CurrentBatchIndex < CurrentBatch.Num())
    {
        const FAssetData& AssetData = CurrentBatch[CurrentBatchIndex];
        UObject* LoadedAsset = CurrentBatchLoadedObjects.FindRef(AssetData.GetSoftObjectPath());

        if (IsValid(LoadedAsset) && ProcessLoadedAsset(LoadedAsset))
        {
            ++SucceededAssetCount;
            CurrentBatchObjects.Add(LoadedAsset);
        }
        else
        {
            ++FailedAssetCount;
            UE_LOG(LogMetaDataOfAssets, Warning, TEXT("[%hs] 无法加载或处理资产: %s"),
                __FUNCTION__, *AssetData.GetSoftObjectPath().ToString());
        }

        ++CurrentBatchIndex;
        ++ProcessedAssetCount;

        if (FPlatformTime::Seconds() >= Deadline)
        {
            break;
        }
    }

    // 为 true 时说明处理时超过了时间预算，这一批还有资产没处理完，下一帧继续处理剩余资产
    if (CurrentBatchIndex < CurrentBatch.Num()) return;

    NextStartIndex += CurrentBatch.Num();
    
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

    // 判断是否所有资产都处理完成
    if (NextStartIndex >= Assets.Num())
    {
		UpdateProgress();
        Finish(true);
    }
    else
    {
        // 未完成则继续请求下一批次
        RequestNextBatch();
    }
}

bool FAssetBatchTask::ProcessLoadedAsset(UObject* LoadedAsset)
{
    if (!IsValid(LoadedAsset)) return false;
    
    // 根据请求的操作，执行相应的处理逻辑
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

void FAssetBatchTask::DeduplicateAssets(TArray<FAssetData>& InOutAssets)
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

void FAssetBatchTask::UpdateProgress()
{
    if (!ProgressWidget.IsValid() || Assets.IsEmpty()) return;

    // 已处理的数量除以总数量
    const float Progress = static_cast<float>(ProcessedAssetCount) / static_cast<float>(Assets.Num());

    // 设置进度条进度
    ProgressWidget->SetProgressPercent(FMath::Clamp(Progress, 0.0f, 1.0f));
}
