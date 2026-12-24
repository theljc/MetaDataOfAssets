// Copyright 2026 ljc. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "FAssetBatchTask.h"
#include "Containers/Ticker.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "AssetTaskAsyncAction.generated.h"


// 保存每批次请求的返回数据
USTRUCT(BlueprintType)
struct METADATAOFASSETS_API FAssetTaskBatchLoadedData
{
	GENERATED_BODY()

	// 已加载的资产
	UPROPERTY(BlueprintReadWrite, Category = "MetaDataOfAssets|Task")
	TArray<TObjectPtr<UObject>> LoadedAssets;

	// 已处理的数量
	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	int32 ProcessedCount = 0;

	// 总数量
	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	int32 TotalCount = 0;
};

// 保存任务请求完成后的返回数据
USTRUCT(BlueprintType)
struct METADATAOFASSETS_API FAssetTaskCompletedData
{
	GENERATED_BODY()

	// 是否成功
	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	bool bSuccess = false;

	// 成功的数量
	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	int32 SucceededCount = 0;
	
	// 失败的数量
	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	int32 FailedCount = 0;
};


DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnAssetTaskEvent,
	FAssetTaskBatchLoadedData, BatchData,
	FAssetTaskCompletedData, CompletedData,
	bool, bCompleted
);


/**
 * 
 */
UCLASS()
class METADATAOFASSETS_API UAssetTaskAsyncAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
	
public:
	
	// 每批次处理完成后都会触发
	UPROPERTY(BlueprintAssignable, Category = "MetaDataOfAssets|Task")
	FOnAssetTaskEvent OnAssetTaskEvent;

	// 加载资产
	UFUNCTION(BlueprintCallable, Category = "MetaDataOfAssets|Task",
		meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UAssetTaskAsyncAction* LoadAssetsForUI(
		UObject* WorldContextObject,
		const TArray<FAssetData>& InAssets);

	virtual void Activate() override;

private:
	
	// 创建和初始化任务
	static UAssetTaskAsyncAction* CreateAction(UObject* WorldContextObject, FAssetTaskRequest&& InRequest);

	// 每批次完成时的处理函数
	void HandleBatchProcessed(
		const TArray<UObject*>& LoadedAssets,
		int32 ProcessedCount,
		int32 TotalCount
	);

	// 全部完成时的处理函数
	void HandleFinished(
		bool bSuccess,
		int32 SucceededCount,
		int32 FailedCount
	);

	// 任务完成时通知
	void BroadcastCompletion(bool bSuccess, int32 SucceededCount, int32 FailedCount);
	
	// 任务失败时清理
	void ScheduleRejectedCompletion();

	// 任务的请求参数
	FAssetTaskRequest Request;
	// 任务请求是否有效
	bool bRequestValid = false;
	// 任务是否已激活
	bool bActivated = false;
	FTSTicker::FDelegateHandle RejectTicker;
};
