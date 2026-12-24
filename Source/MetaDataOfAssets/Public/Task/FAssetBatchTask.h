// Copyright 2026 ljc. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "Containers/Ticker.h"

class SNotificationItem;
struct FStreamableHandle;
class SProgressBarNotification_ScanAsset;


// 任务可选的操作
enum class EAssetTaskOperation : uint8
{
	None,
	LoadOnly,
	SyncAsset
};


// 任务的请求参数
struct FAssetTaskRequest
{
	EAssetTaskOperation Operation = EAssetTaskOperation::None;
	TArray<FAssetData> Assets;
};

DECLARE_DELEGATE_ThreeParams(
	FOnAssetTaskBatch,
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


class FAssetBatchTask : public TSharedFromThis<FAssetBatchTask>
{

public:
	
	explicit FAssetBatchTask(const FAssetTaskRequest& InRequest, const int32 InBatchSize);

	// 开始任务
	void Start();
	
	// 结束任务
	void Finish(const bool bSuccess);

	// 每批次处理完成后触发
	FOnAssetTaskBatch OnBatchProcessed;

	// 全部完成时触发
	FOnAssetTaskFinished OnFinished;
	
private:

	// 请求下一批次
	void RequestNextBatch();

	// 当前批次完成时
	void OnBatchLoadComplete();

	// 每帧执行处理
	bool TaskTick(float DeltaTime);

	// 处理当前批次
	void ProcessCurrentBatch();

	// 处理已加载的资产
	bool ProcessLoadedAsset(UObject* LoadedAsset);

	// 去重资产列表
	static void DeduplicateAssets(TArray<FAssetData>& InOutAssets);

	// 更新进度条通知
	void UpdateProgress();
	

	// 任务的请求参数
	FAssetTaskRequest Request;
	
	// 需要处理的资产列表
	TArray<FAssetData> Assets;

	// 当前批次处理的资产
	TArray<FAssetData> CurrentBatch;
	// 当前批次已加载的资产对象
	TArray<UObject*> CurrentBatchObjects;
	// 确保资产加载后返回的顺序与请求时的顺序一致
	TMap<FSoftObjectPath, UObject*> CurrentBatchLoadedObjects;
	// 当前批次的索引
	int32 CurrentBatchIndex = 0;
	// 下一批次的起始索引
	int32 NextStartIndex = 0;
	
	// 进度条控件
	TSharedPtr<SProgressBarNotification_ScanAsset> ProgressWidget;
	// 进度条通知
	TSharedPtr<SNotificationItem> ProgressNotification;
	
	FTSTicker::FDelegateHandle TaskTickHandle;
	TSharedPtr<FStreamableHandle> StreamableHandle;
	
	// 每帧最多处理的资产数量
	int32 BatchSize = 32;
	// 每帧处理的时间预算，避免单个批次耗时过长
	double TimeBudgetSeconds = 0.01;

	// 处理成功的资产数量
	int32 SucceededAssetCount = 0;
	// 处理失败的资产数量
	int32 FailedAssetCount = 0;
	// 已处理的资产数量
	int32 ProcessedAssetCount = 0;
	
	// 防止重复执行
	bool bFinished = false;
	// 当前批次是否已加载完成
	bool bBatchLoaded = false;
	
};
