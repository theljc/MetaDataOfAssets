// Fill out your copyright notice in the Description page of Project Settings.


#include "Task/AssetTaskAsyncAction.h"

#include "Global/MetaDataOfAssetsGlobal.h"
#include "Log/MetaDataOfAssetsLogChannel.h"
#include "Manager/EUSS_MetaDataManager.h"

UAssetTaskAsyncAction* UAssetTaskAsyncAction::LoadAssetsForUI(UObject* WorldContextObject,
	const TArray<FAssetData>& InAssets)
{
	FAssetTaskRequest Request;
	Request.Operation = EAssetTaskOperation::LoadOnly;
	Request.Assets = InAssets;
	
	return CreateAction(WorldContextObject, MoveTemp(Request));
}

// UAssetTaskAsyncAction* UAssetTaskAsyncAction::SyncAssets(UObject* WorldContextObject,
//                                                          const TArray<FAssetData>& InAssets)
// {
// 	FAssetTaskRequest Request;
// 	Request.Operation = EAssetTaskOperation::SyncAsset;
// 	Request.Assets = InAssets;
// 	
// 	return CreateAction(WorldContextObject, MoveTemp(Request));
// }

void UAssetTaskAsyncAction::Activate()
{
	if (bActivated) return;
	
	bActivated = true;

	if (!bRequestValid)
	{
		ScheduleRejectedCompletion();
		return;
	}

	UEUSS_MetaDataManager* MetaDataManager = MetaDataOfAssetsGlobal::GetMetaDataManagerSafe();
	if (!MetaDataManager)
	{
		ScheduleRejectedCompletion();
		return;
	}

	const bool bStarted = MetaDataManager->StartAssetTask(
		Request,
		FOnAssetTaskBatch::CreateUObject(
			this,
			&UAssetTaskAsyncAction::HandleBatchProcessed
		),
		FOnAssetTaskFinished::CreateUObject(
			this,
			&UAssetTaskAsyncAction::HandleFinished
		)
	);

	if (!bStarted)
	{
		UE_LOG(
			LogMetaDataOfAssets,
			Warning,
			TEXT("[%hs] 不能重复执行"),
			__FUNCTION__
		);
		ScheduleRejectedCompletion();
	}
}

UAssetTaskAsyncAction* UAssetTaskAsyncAction::CreateAction(UObject* WorldContextObject, FAssetTaskRequest&& InRequest)
{
	UAssetTaskAsyncAction* Action = NewObject<UAssetTaskAsyncAction>(
		WorldContextObject ? WorldContextObject : GetTransientPackage()
	);
	if (!Action) return nullptr;

	Action->Request = MoveTemp(InRequest);
	Action->bRequestValid =
		Action->Request.Operation != EAssetTaskOperation::None
		&& !Action->Request.Assets.IsEmpty();
	Action->AddToRoot();
	
	return Action;
}

void UAssetTaskAsyncAction::HandleBatchProcessed(const TArray<UObject*>& LoadedAssets, int32 ProcessedCount,
                                                 int32 TotalCount)
{
	FAssetTaskBatchLoadedData BatchData;
	BatchData.LoadedAssets.Reserve(LoadedAssets.Num());
	for (UObject* LoadedAsset : LoadedAssets)
	{
		BatchData.LoadedAssets.Add(LoadedAsset);
	}
	BatchData.ProcessedCount = ProcessedCount;
	BatchData.TotalCount = TotalCount;
	
	OnAssetTaskEvent.Broadcast(BatchData, FAssetTaskCompletedData(), false);
}

void UAssetTaskAsyncAction::HandleFinished(bool bSuccess, int32 SucceededCount, int32 FailedCount)
{
	BroadcastCompletion(bSuccess, SucceededCount, FailedCount);
	RemoveFromRoot();
}

void UAssetTaskAsyncAction::BroadcastCompletion(bool bSuccess, int32 SucceededCount, int32 FailedCount)
{
	FAssetTaskCompletedData CompletedData;
	CompletedData.bSuccess = bSuccess;
	CompletedData.SucceededCount = SucceededCount;
	CompletedData.FailedCount = FailedCount;

	OnAssetTaskEvent.Broadcast(FAssetTaskBatchLoadedData(), CompletedData, true);
}

void UAssetTaskAsyncAction::ScheduleRejectedCompletion()
{
	// 延迟一帧清理
	RejectTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateWeakLambda(
			this,
			[this](float)
			{
				RejectTicker.Reset();
				BroadcastCompletion(false, 0, 0);
				RemoveFromRoot();
				return false;
			}
		)
	);

	if (!RejectTicker.IsValid())
	{
		BroadcastCompletion(false, 0, 0);
		RemoveFromRoot();
	}
}
