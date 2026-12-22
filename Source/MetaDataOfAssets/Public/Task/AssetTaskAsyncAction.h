// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "FAssetScanTask.h"
#include "Containers/Ticker.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "AssetTaskAsyncAction.generated.h"


USTRUCT(BlueprintType)
struct METADATAOFASSETS_API FAssetTaskBatchLoadedData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "MetaDataOfAssets|Task")
	TArray<TObjectPtr<UObject>> LoadedAssets;

	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	int32 ProcessedCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	int32 TotalCount = 0;
};


USTRUCT(BlueprintType)
struct METADATAOFASSETS_API FAssetTaskCompletedData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "MetaDataOfAssets|Task")
	int32 SucceededCount = 0;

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
	
	/** Called once per processed batch with the loaded asset objects. */
	UPROPERTY(BlueprintAssignable, Category = "MetaDataOfAssets|Task")
	FOnAssetTaskEvent OnAssetTaskEvent;

	/** Loads assets only and returns the loaded asset objects. */
	UFUNCTION(BlueprintCallable, Category = "MetaDataOfAssets|Task",
		meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UAssetTaskAsyncAction* LoadAssetsForUI(
		UObject* WorldContextObject,
		const TArray<FAssetData>& InAssets);

	/** Loads assets in batches and synchronizes their metadata. */
	// UFUNCTION(
	// 	BlueprintCallable,
	// 	Category = "MetaDataOfAssets|Task",
	// 	meta = (
	// 		BlueprintInternalUseOnly = "true",
	// 		WorldContext = "WorldContextObject",
	// 		DisplayName = "Sync Assets"
	// 	)
	// )
	// static UAssetTaskAsyncAction* SyncAssets(
	// 	UObject* WorldContextObject,
	// 	const TArray<FAssetData>& InAssets
	// );

	virtual void Activate() override;

private:
	
	static UAssetTaskAsyncAction* CreateAction(
		UObject* WorldContextObject,
		FAssetTaskRequest&& InRequest
	);

	void HandleBatchProcessed(
		const TArray<UObject*>& LoadedAssets,
		int32 ProcessedCount,
		int32 TotalCount
	);

	void HandleFinished(
		bool bSuccess,
		int32 SucceededCount,
		int32 FailedCount
	);

	void BroadcastCompletion(bool bSuccess, int32 SucceededCount, int32 FailedCount);
	
	// 任务失败时清理
	void ScheduleRejectedCompletion();

	FAssetTaskRequest Request;
	FTSTicker::FDelegateHandle RejectTicker;
	bool bRequestValid = false;
	bool bActivated = false;
};
