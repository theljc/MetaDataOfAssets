// Copyright 2026 ljc. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "Containers/Ticker.h"

class SNotificationItem;
struct FStreamableHandle;
class SProgressBarNotification_ScanAsset;


/** Operation executed while each asset batch is processed. */
enum class EAssetTaskOperation : uint8
{
	None,
	LoadOnly,
	SyncAsset
};


/** Immutable request data used by FAssetSyncTask. */
struct FAssetTaskRequest
{
	EAssetTaskOperation Operation = EAssetTaskOperation::None;
	TArray<FAssetData> Assets;
	// TArray<FAssetData> SourceAssets;
	// TMap<FName, FString> MetaData;
};


DECLARE_DELEGATE_ThreeParams(
	FOnAssetTaskBatch,
	// const TArray<FAssetMetaDataSnapshot>&,
	const TArray<UObject*>&,
	int32,
	int32
);

DECLARE_DELEGATE_ThreeParams(
	FOnAssetTaskFinished,
	bool,
	int32,
	int32
);


class FAssetSyncTask : public TSharedFromThis<FAssetSyncTask>
{
	
public:
	
	explicit FAssetSyncTask(const FAssetTaskRequest& InRequest, const int32 InBatchSize);

	// 开始任务
	void Start();
	
	// 结束任务
	void Finish(const bool bSuccess);

	/** Called after each target batch has been fully processed. */
	FOnAssetTaskBatch OnBatchProcessed;

	/** Called once when the task completes or is cancelled. */
	FOnAssetTaskFinished OnFinished;
	
private:

	/** Requests the next asset batch. */
	void RequestNextBatch();

	/** Streamable callback after the current batch has been loaded. */
	void OnBatchLoadComplete();

	/** Main per-frame ticker. */
	bool TaskTick(float DeltaTime);

	/** Processes the currently loaded asset batch. */
	void ProcessCurrentBatch();

	/** Applies the configured operation to a loaded asset. */
	bool ProcessLoadedAsset(UObject* LoadedAsset);

	/** Deduplicates an asset list by soft object path while preserving order. */
	static void DeduplicateAssets(TArray<FAssetData>& InOutAssets);

	/** Updates the Slate progress notification. */
	void UpdateProgress();
	
	// 加载完成时
	// void OnLoadComplete();
	// 分批同步资产
	// bool SyncTick(float DeltaTime);

	/** Task payload. */
	FAssetTaskRequest Request;
	
	// 需要处理的资产列表
	TArray<FAssetData> Assets;

	/** Current loaded batch. */
	TArray<FAssetData> CurrentBatch;
	TArray<UObject*> CurrentBatchObjects;
	// 确保资产加载后返回的顺序与请求时的顺序一致
	TMap<FSoftObjectPath, UObject*> CurrentBatchLoadedObjects;
	int32 CurrentBatchIndex = 0;

	// 下一个需要处理的资产索引
	int32 NextAssetIndex = 0;
	
	// 进度条控件
	TSharedPtr<SProgressBarNotification_ScanAsset> ProgressWidget;
	// 进度条通知
	TSharedPtr<SNotificationItem> ProgressNotification;
	
	FTSTicker::FDelegateHandle TaskTickHandle;
	TSharedPtr<FStreamableHandle> StreamableHandle;

	// 当前同步到的资产索引
	// int32 NextSyncIndex = 0;
	// 每帧最多同步的资产数量
	int32 BatchSize = 32;
	// 每帧同步的时间预算，避免单个批次耗时过长
	double TimeBudgetSeconds = 0.01;

	// 处理成功的资产数量
	int32 SucceededAssetCount = 0;
	// 处理失败的资产数量
	int32 FailedAssetCount = 0;
	// 已处理的资产数量
	int32 ProcessedAssetCount = 0;
	
	// 防止重复执行
	bool bFinished = false;
	bool bBatchLoaded = false;
	
};
