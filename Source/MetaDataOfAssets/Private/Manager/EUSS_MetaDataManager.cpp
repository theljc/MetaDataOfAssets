// Copyright 2026 ljc. All rights reserved.

#include "Manager/EUSS_MetaDataManager.h"
#include "EditorAssetLibrary.h"
#include "Settings/MetaDataOfAssetsSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "Engine/AssetManagerSettings.h"
#include "Log/MetaDataOfAssetsLogChannel.h"
#include "Task/FAssetBatchTask.h"
#include "Global/MetaDataOfAssetsGlobal.h"


void UEUSS_MetaDataManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UMetaDataOfAssetsSettings* Settings = GetDefault<UMetaDataOfAssetsSettings>();
	if (!IsValid(Settings)) return;

	// 只有编辑器重启后才重新赋值
	bAllowManageAssetRegistryTagsDelete = Settings->bAllowManageAssetRegistryTagsDelete;
	
}

void UEUSS_MetaDataManager::Deinitialize()
{
	if (AssetBatchTask.IsValid())
	{
		// 取消资产同步任务
		AssetBatchTask->Finish(false);
		AssetBatchTask.Reset();
	}
	
	Super::Deinitialize();
}

void UEUSS_MetaDataManager::SetAddedAssets(const TArray<FSoftObjectPath>& InAssetPaths)
{
	AddedAssets = InAssetPaths;
}

TArray<FSoftObjectPath> UEUSS_MetaDataManager::GetAddedAssets() const
{
	return AddedAssets;
}

TArray<FScanDirectorySetting> UEUSS_MetaDataManager::GetNormalizedPathSettings(const TArray<FScanDirectorySetting>& InSettings)
{
	TArray<FScanDirectorySetting> Result;

	if (InSettings.IsEmpty()) return Result;

	// 保存相同路径的多个配置
	TMap<FString, FScanDirectorySetting> UniqueSettingsByPath;

	// 规范化路径，并按路径合并重复配置
	for (const FScanDirectorySetting& PathSetting : InSettings)
	{
		FScanDirectorySetting Normalized = PathSetting;
		FPaths::NormalizeDirectoryName(Normalized.Directory.Path);

		const FString PathKey = Normalized.Directory.Path.ToLower();
		if (FScanDirectorySetting* ExistingSetting = UniqueSettingsByPath.Find(PathKey))
		{
			// 同一路径存在递归和非递归配置时，合并为递归配置
			ExistingSetting->bRecursive |= Normalized.bRecursive;
		}
		else
		{
			// 确保相同路径的多个配置只保留一条
			UniqueSettingsByPath.Add(PathKey, MoveTemp(Normalized));
		}
	}

	// 获得合并后的路径配置
	TArray<FScanDirectorySetting> NormalizedSettings;
	NormalizedSettings.Reserve(UniqueSettingsByPath.Num());
	for (TPair<FString, FScanDirectorySetting>& Pair : UniqueSettingsByPath)
	{
		NormalizedSettings.Add(MoveTemp(Pair.Value));
	}

	// 按路径长度排序，短路径优先
	NormalizedSettings.Sort([](const FScanDirectorySetting& A, const FScanDirectorySetting& B)
	{
		if (A.Directory.Path.Len() != B.Directory.Path.Len())
		{
			return A.Directory.Path.Len() < B.Directory.Path.Len();
		}

		return A.Directory.Path < B.Directory.Path;
	});

	// 过滤掉被父目录递归扫描覆盖的子目录
	for (const FScanDirectorySetting& Current : NormalizedSettings)
	{
		bool bIsCovered = false;
		for (const FScanDirectorySetting& Effective : Result)
		{
			// IsUnderDirectory 判断 Current 路径是否在 Effective 路径下
			if (Effective.bRecursive &&
				FPaths::IsUnderDirectory(Current.Directory.Path, Effective.Directory.Path))
			{
				bIsCovered = true;
				break;
			}
		}

		if (!bIsCovered)
		{
			Result.Add(Current);
		}
	}

	return Result;
}

void UEUSS_MetaDataManager::SyncAssetsInDirectory()
{
	// 是否允许管理元数据删除，不允许则不需要扫描资产
	if (!bAllowManageAssetRegistryTagsDelete) return;
	
	const UMetaDataOfAssetsSettings* Settings = GetDefault<UMetaDataOfAssetsSettings>();
	if (!IsValid(Settings)) return;

	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	// 获得规范化的路径
	TArray<FScanDirectorySetting> NormalizedPathSettings = GetNormalizedPathSettings(Settings->ScanSettings);

	TArray<FAssetData> AssetDataList;

	// 获得路径下所有的资产数据
	for (FScanDirectorySetting& Setting : NormalizedPathSettings)
	{
		if (Setting.Directory.Path.IsEmpty()) continue;
		
		TArray<FAssetData> AssetDataList_Sub;
		AssetRegistry.GetAssetsByPath(FName(*Setting.Directory.Path), AssetDataList_Sub, Setting.bRecursive);

		AssetDataList.Append(AssetDataList_Sub);
	}
	
	if (AssetDataList.IsEmpty()) return;

	FAssetTaskRequest Request;
	Request.Operation = EAssetTaskOperation::SyncAsset;
	Request.Assets = MoveTemp(AssetDataList);

	StartAssetTask(Request, FOnAssetTaskBatch(), FOnAssetTaskFinished());
}

void UEUSS_MetaDataManager::OnTaskFinished(FAssetBatchTask* InFinishedTask)
{
	// 任务结束后，重置指针
	if (AssetBatchTask.IsValid() && AssetBatchTask.Get() == InFinishedTask)
	{
		AssetBatchTask.Reset();
	}
}

bool UEUSS_MetaDataManager::StartAssetTask(const FAssetTaskRequest& InRequest, FOnAssetTaskBatch InOnBatch,
	FOnAssetTaskFinished InOnFinished)
{
	if (InRequest.Operation == EAssetTaskOperation::None
		|| InRequest.Assets.IsEmpty())
	{
		return false;
	}

	if (AssetBatchTask.IsValid())
	{
		UE_LOG(LogMetaDataOfAssets, Warning, TEXT("[%hs] 已有任务正在执行"), __FUNCTION__);
		return false;
	}

	const UMetaDataOfAssetsSettings* Settings = GetDefault<UMetaDataOfAssetsSettings>();
	const int32 BatchSize = Settings ? FMath::Max(1, Settings->SyncBatchSize) : 32;

	AssetBatchTask = MakeShared<FAssetBatchTask>(InRequest, BatchSize);
	AssetBatchTask->OnBatchProcessed = MoveTemp(InOnBatch);
	AssetBatchTask->OnFinished = MoveTemp(InOnFinished);
	AssetBatchTask->Start();
	
	return true;
}

void UEUSS_MetaDataManager::CalcAssetTagStateBaseline(UObject* InAsset)
{
	if (!IsValid(InAsset)) return;

	const FSoftObjectPath AssetPath(InAsset);
	// 已存在表示资产已经被同步过
	if (AssetTagStates.Contains(AssetPath)) return;
	
	// 资产首次同步时，添加元数据快照
	FAssetMetaDataState& Baseline = AssetTagStates.Add(AssetPath);
	Baseline.MetaDataSnapshot = UEditorAssetLibrary::GetMetadataTagValues(InAsset);
}

FMetaDataUpdateResult UEUSS_MetaDataManager::UpdateAssetTagStates(UObject* InAsset)
{
	FMetaDataUpdateResult Result;
	if (!IsValid(InAsset)) return Result;

	TMap<FName, FString> ObjectMetaDataMap = UEditorAssetLibrary::GetMetadataTagValues(InAsset);

	/**
	 * 每次同步都确保当前资产的元数据 Tag 已注册 
	 * 确保即使手动添加或移除 MetaDataTagsForAssetRegistry，也不会影响元数据的同步
	 */
	TArray<FName> CurrentMetaDataTags;
	ObjectMetaDataMap.GetKeys(CurrentMetaDataTags);
	if (AddTagToAssetRegistry(CurrentMetaDataTags))
	{
		Result.bRegistryTagsChanged = true;
	}
	
	// 构建 FSoftObjectPath
	FSoftObjectPath AssetPath(InAsset);

	// 查找资产已保存的元数据快照
	FAssetMetaDataState* ExistingTagMap = AssetTagStates.Find(AssetPath);
	const bool bHadExistingState = ExistingTagMap != nullptr;

	TMap<FName, FString> PreviousMetaData;
	TSet<FName> PreviousCountedTags;
	if (ExistingTagMap)
	{
		PreviousMetaData = ExistingTagMap->MetaDataSnapshot;
		PreviousCountedTags = ExistingTagMap->CountedTags;
	}

	// 只移除真实删除的 Tag
	bool bAnyMetaDataDeleted = false;
	TArray<FName> TagsToRemove;
	for (const TPair<FName, FString>& Previous : PreviousMetaData)
	{
		if (!ObjectMetaDataMap.Contains(Previous.Key))
		{
			Result.bRegistryTagsChanged = true;
			Result.bAssetChanged |= bHadExistingState;
			bAnyMetaDataDeleted = true;
			
			if (PreviousCountedTags.Contains(Previous.Key))
			{
				TagsToRemove.Add(Previous.Key);
			}
		}
	}
	
	if (!TagsToRemove.IsEmpty())
	{
		RemoveTagFromRegisteredTags(TagsToRemove, InAsset);
	}

	// 只添加真实新增的 Tag
	bool bAnyMetaDataModified = false;
	TSet<FName> CurrentCountedTags;
	TArray<FName> TagsToAdd;
	for (const TPair<FName, FString>& Current : ObjectMetaDataMap)
	{
		const FString* PreviousValue = PreviousMetaData.Find(Current.Key);
		if (!PreviousValue)
		{
			Result.bRegistryTagsChanged = true;
			Result.bAssetChanged |= bHadExistingState;

			TagsToAdd.Add(Current.Key);
			
			if (bAllowManageAssetRegistryTagsDelete)
			{
				CurrentCountedTags.Add(Current.Key);
			}
		}
		else
		{
			if (PreviousCountedTags.Contains(Current.Key))
			{
				CurrentCountedTags.Add(Current.Key);
			}

			if (*PreviousValue != Current.Value)
			{
				bAnyMetaDataModified = true;
				Result.bAssetChanged = true;
				Result.bRegistryTagsChanged = true;
			}
		}
	}
	
	if (!TagsToAdd.IsEmpty())
	{
		AddTagToRegisteredTags(TagsToAdd, InAsset);
	}

	// 最后使用真实元数据覆盖快照
	FAssetMetaDataState& NewTagMap = AssetTagStates.FindOrAdd(AssetPath);
	NewTagMap.MetaDataSnapshot = MoveTemp(ObjectMetaDataMap);
	NewTagMap.CountedTags = MoveTemp(CurrentCountedTags);

	if (bAnyMetaDataModified)
	{
		OnMetaDataModified.Broadcast(InAsset);
	}
	
	if (bAnyMetaDataDeleted)
	{
		OnMetaDataDeleted.Broadcast(InAsset);
	}
	
	return Result;
}

void UEUSS_MetaDataManager::RemoveFromAssetTagStates(const FSoftObjectPath& InAssetPath)
{
	FAssetMetaDataState* TagMapToRemove = AssetTagStates.Find(InAssetPath);
	// 判断资产是否已同步过
	if (!TagMapToRemove) return;

	if (bAllowManageAssetRegistryTagsDelete)
	{
		TArray<FName> TagsToRemove;
		for (const FName& CountedTag : TagMapToRemove->CountedTags)
		{
			// 查找 Tag 的引用计数
			int32* CountPtr = RegisteredTags.Find(CountedTag);
			if (!CountPtr) continue;

			int32& Count = *CountPtr;
			// 引用计数减 1
			--Count;

			// 引用计数为 0 时，从资产注册表移除
			if (Count <= 0)
			{
				RegisteredTags.Remove(CountedTag);
				TagsToRemove.Add(CountedTag);
			}
		}
		
		RemoveTagFromAssetRegistry(TagsToRemove);
	}

	AssetTagStates.Remove(InAssetPath);
}

void UEUSS_MetaDataManager::RemoveAddedAsset(const FSoftObjectPath& InAssetPath)
{
	// 从 AddedAssets 中移除 InAssetPath 对应的资产
	AddedAssets.RemoveAll(
		[&InAssetPath](const FSoftObjectPath& AssetPath)
		{
			return AssetPath == InAssetPath;
		});
}

void UEUSS_MetaDataManager::OnAssetRemoved(const FAssetData& InAssetData)
{
	const FSoftObjectPath AssetPath(InAssetData.GetSoftObjectPath());

	RemoveAddedAsset(AssetPath);

	// 无论是否自动管理 AssetRegistry 标签的删除，删除资产都必须清理缓存状态
	RemoveFromAssetTagStates(AssetPath);

	// 资产删除通知
	OnAssetDeleted.Broadcast(AssetPath);
}

void UEUSS_MetaDataManager::OnAssetMoved(
	const FAssetData& InAssetData,
	const FString& InOldObjectPath)
{
	const FSoftObjectPath OldPath(InOldObjectPath);
	const FSoftObjectPath NewPath(InAssetData.GetSoftObjectPath());
	if (OldPath == NewPath || !OldPath.IsValid()) return;

	// 不迁移旧状态，移动后由用户重新添加并同步新路径
	RemoveAddedAsset(OldPath);
	RemoveFromAssetTagStates(OldPath);
}

void UEUSS_MetaDataManager::AddMetaData(UObject* InAsset, const TArray<FName>& InTagToAdd, const TArray<FString>& InValueToAdd)
{
	if (!IsValid(InAsset) ||
		InTagToAdd.Num() == 0 ||
		InTagToAdd.Num() != InValueToAdd.Num())
	{
		UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : Asset 无效或 Tag 与 Value 数组数量不匹配"), __FUNCTION__);
		return;
	}

	// 计算元数据快照
	CalcAssetTagStateBaseline(InAsset);

	// 同时使用该 Map 判断键是否重复
	TMap<FName, FString> CurrentMetaData =
		UEditorAssetLibrary::GetMetadataTagValues(InAsset);

	for (int32 Index = 0; Index < InTagToAdd.Num(); ++Index)
	{
		FName Tag = InTagToAdd[Index];
		if (Tag.IsNone()) continue;
		
		FString Value = InValueToAdd[Index];
		
		const FString* CurrentValue = CurrentMetaData.Find(Tag);
		// 键和值都相同则不重复添加
		if (CurrentValue && CurrentValue->Equals(Value)) continue;
		
		// 添加元数据
		UEditorAssetLibrary::SetMetadataTag(InAsset, Tag, Value);
		// 添加到 Map（不影响实际的元数据），用于判断传入的键是否有重复
		CurrentMetaData.Add(Tag, Value);
	}
	
	// 同步资产
	SyncAsset(InAsset);
}

void UEUSS_MetaDataManager::ModifyMetaData(UObject* InAsset, const TArray<FName>& InTagToModify, const TArray<FString>& InValueToModify)
{
	if (!IsValid(InAsset) ||
		InTagToModify.Num() == 0 ||
		InTagToModify.Num() != InValueToModify.Num())
	{
		UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : Asset 无效或 Tag 与 Value 数组数量不匹配"), __FUNCTION__);
		return;
	}
	
	// 计算元数据快照
	CalcAssetTagStateBaseline(InAsset);

	TMap<FName, FString> CurrentMetaData =
		UEditorAssetLibrary::GetMetadataTagValues(InAsset);

	for (int32 Index = 0; Index < InTagToModify.Num(); ++Index)
	{
		FName Tag = InTagToModify[Index];
		if (Tag.IsNone()) continue;
		
		FString Value = InValueToModify[Index];
		
		const FString* CurrentValue = CurrentMetaData.Find(Tag);
		// 键不存在或值相同则不修改
		if (!CurrentValue || CurrentValue->Equals(Value)) continue;
		
		// 修改元数据
		UEditorAssetLibrary::SetMetadataTag(InAsset, Tag, Value);
		CurrentMetaData.Add(Tag, Value);
	}
	
	// 同步资产
	SyncAsset(InAsset);
}

void UEUSS_MetaDataManager::DeleteMetaData(UObject* InAsset, const TArray<FName>& InTagToDelete)
{
	if (!IsValid(InAsset) || InTagToDelete.Num() == 0)
	{
		UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : Asset 无效或 Tag 数组为空"), __FUNCTION__);
		return;
	}

	// 计算元数据快照
	CalcAssetTagStateBaseline(InAsset);

	for (int32 Index = 0; Index < InTagToDelete.Num(); ++Index)
	{
		FName Tag = InTagToDelete[Index];
		if (Tag.IsNone()) continue;
		
		TMap<FName, FString> CurrentMetaData =
				UEditorAssetLibrary::GetMetadataTagValues(InAsset);
		// 如果 Tag 不存在则不删除
		if (!CurrentMetaData.Contains(Tag)) continue;
		
		// 删除元数据
		UEditorAssetLibrary::RemoveMetadataTag(InAsset, Tag);
	}
	
	// 同步资产
	SyncAsset(InAsset);
}

void UEUSS_MetaDataManager::CopyMetaData(const TArray<UObject*> InSourceAsset, const TArray<UObject*> InTargetAsset)
{
	if (InSourceAsset.Num() == 0 || InTargetAsset.Num() == 0) return;

	// 数组中键表示资产对象，值表示该资产的元数据
	TArray<TPair<UObject*, TMap<FName, FString>>> ValidSources;
	ValidSources.Reserve(InSourceAsset.Num());

	// 获得源资产和其对应的元数据
	for (UObject* SourceAssetObj : InSourceAsset)
	{
		if (!IsValid(SourceAssetObj))
		{
			continue;
		}

		ValidSources.Emplace(
			SourceAssetObj,
			UEditorAssetLibrary::GetMetadataTagValues(SourceAssetObj));
	}

	// 遍历目标资产
	for (UObject* TargetAssetObj : InTargetAsset)
	{
		if (!IsValid(TargetAssetObj))
		{
			continue;
		}

		// 计算元数据快照
		CalcAssetTagStateBaseline(TargetAssetObj);

		// 获得目标资产的元数据
		TMap<FName, FString> TargetAssetMetaDatas =
			UEditorAssetLibrary::GetMetadataTagValues(TargetAssetObj);

		bool bTargetChanged = false;

		// 遍历源资产数组
		for (const TPair<UObject*, TMap<FName, FString>>& Source : ValidSources)
		{
			// 遍历每个源资产的元数据
			for (const TPair<FName, FString>& SourceAssetMetaData : Source.Value)
			{
				// 判断目标资产是否不包含此元数据
				if (!TargetAssetMetaDatas.Contains(SourceAssetMetaData.Key))
				{
					// 不包含则添加
					UEditorAssetLibrary::SetMetadataTag(
						TargetAssetObj,
						SourceAssetMetaData.Key,
						SourceAssetMetaData.Value);

					TargetAssetMetaDatas.Add(
						SourceAssetMetaData.Key,
						SourceAssetMetaData.Value);

					bTargetChanged = true;
				}
			}
		}

		// 如果目标资产的元数据有变化则同步资产
		if (bTargetChanged)
		{
			SyncAsset(TargetAssetObj);

			// 每对源资产和目标资产都触发广播
			for (const TPair<UObject*, TMap<FName, FString>>& Source : ValidSources)
			{
				OnMetaDataCopied.Broadcast(Source.Key, TargetAssetObj);
			}
		}
	}
}

void UEUSS_MetaDataManager::SyncAsset(UObject* InAsset)
{
	if (!IsValid(InAsset))
	{
		UE_LOG(LogMetaDataOfAssets, Warning, TEXT("[%hs] : Asset 无效"), __FUNCTION__);
		return;
	}
	
	// 根据保存的快照，更新 AssetTagStates
	const FMetaDataUpdateResult UpdateResult = UpdateAssetTagStates(InAsset);

#if METADATAOFASSETS_ENGINE_VERSION_AT_LEAST(5, 2)
	
	if (UpdateResult.bAssetChanged)
	{
		// 资产元数据对比快照发生了变化，必须进行保存
		if (!UEditorAssetLibrary::SaveLoadedAsset(InAsset, false))
		{
			UE_LOG(LogMetaDataOfAssets, Warning, TEXT("[%hs] : 资产保存失败: %s"),
				__FUNCTION__, *InAsset->GetPathName());
			
		#if METADATAOFASSETS_ENGINE_VERSION_AT_LEAST(5, 4)
			// 保存失败时至少刷新资产注册表的搜索数据
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(
				TEXT("AssetRegistry")).Get().AssetUpdateTags(
					InAsset,
					EAssetRegistryTagsCaller::Fast);
		#else
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(
				TEXT("AssetRegistry")).Get().AssetFullyUpdateTags(InAsset);
		#endif
			
		}
	}
	else if (UpdateResult.bRegistryTagsChanged)
	{
		
	#if METADATAOFASSETS_ENGINE_VERSION_AT_LEAST(5, 4)
		// 扫描资产时，不保存资产
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(
			TEXT("AssetRegistry")).Get().AssetUpdateTags(
				InAsset,
				EAssetRegistryTagsCaller::Fast);
	#else
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(
			TEXT("AssetRegistry")).Get().AssetFullyUpdateTags(InAsset);
	#endif
		
	}
	
#else
	
	// 5.1 版本没有 AssetFullyUpdateTags 或 AssetUpdateTags，只能强制保存资产
	if (!UEditorAssetLibrary::SaveLoadedAsset(InAsset, false))
	{
		UE_LOG(LogMetaDataOfAssets, Warning, TEXT("[%hs] : 资产保存失败: %s"),
			__FUNCTION__, *InAsset->GetPathName());
	}
#endif

	OnAssetSynced.Broadcast(InAsset);
}

void UEUSS_MetaDataManager::AddTagToRegisteredTags(const TArray<FName>& InTagToAdd, UObject* InAsset)
{
	if (InTagToAdd.Num() == 0 || !IsValid(InAsset))
	{
		UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : TagToAdd 为空或 Asset 无效"), __FUNCTION__);
		return;
	}

	// 仅添加模式，不增加引用计数
	if (!bAllowManageAssetRegistryTagsDelete)
	{
		AddTagToAssetRegistry(InTagToAdd);
		
		OnMetaDataAdded.Broadcast(InAsset);
		
		return;
	}

	for (int i = 0; i < InTagToAdd.Num(); ++i)
	{
		int32& Count = RegisteredTags.FindOrAdd(InTagToAdd[i]);
		// 引用计数加 1
		Count++;
	}
	
	// 注册 Tag 到 AssetRegistry
	AddTagToAssetRegistry(InTagToAdd);

	OnMetaDataAdded.Broadcast(InAsset);
}

void UEUSS_MetaDataManager::RemoveTagFromRegisteredTags(const TArray<FName>& InTagToRemove, UObject* InAsset)
{
	if (InTagToRemove.Num() == 0 || !IsValid(InAsset))
	{
		UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : TagToRemove 为空或 Asset 无效"), __FUNCTION__);
		return;
	}
	
	// 仅添加模式，不从 AssetRegistry 中移除
	if (!bAllowManageAssetRegistryTagsDelete) return;

	TArray<FName> TagsToRemove;
	for (int i = 0; i < InTagToRemove.Num(); ++i)
	{
		// 获得当前 Tag 的引用计数
		int32* CountPtr = RegisteredTags.Find(InTagToRemove[i]);
		if (!CountPtr) continue;
		
		int32& Count = *CountPtr;
		if (Count <= 0)
		{
			UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : RegisteredTags 中 %s 的引用计数为 %d"), __FUNCTION__, *InTagToRemove[i].ToString(), Count);
			RegisteredTags.Remove(InTagToRemove[i]);
			continue;
		}
		
		// 引用计数减 1
		--Count;
		if (Count == 0)
		{
			RegisteredTags.Remove(InTagToRemove[i]);
			TagsToRemove.Add(InTagToRemove[i]);
		}
	}
	
	if (TagsToRemove.Num() > 0)
	{
		// 引用计数归零，从 AssetRegistry 中删除
		RemoveTagFromAssetRegistry(TagsToRemove);
	}
}

bool UEUSS_MetaDataManager::AddTagToAssetRegistry(const TArray<FName>& InTagToAdd)
{
	// 获得 UAssetManagerSettings
	UAssetManagerSettings* Settings = GetMutableDefault<UAssetManagerSettings>();
	if (!Settings)
	{
		UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : UAssetManagerSettings 无效"), __FUNCTION__);
		return false;
	}

	bool bSettingsChanged = false;
	bool bGlobalChanged = false;
	TSet<FName>& GlobalTagsForAssetRegistry = UObject::GetMetaDataTagsForAssetRegistry();

	for (int i = 0; i < InTagToAdd.Num(); ++i)
	{
		if (InTagToAdd[i].IsNone()) continue;
		
		if (!Settings->MetaDataTagsForAssetRegistry.Contains(InTagToAdd[i]))
		{
			Settings->MetaDataTagsForAssetRegistry.Add(InTagToAdd[i]);
			bSettingsChanged = true;
		}
		
		if (!GlobalTagsForAssetRegistry.Contains(InTagToAdd[i]))
		{
			GlobalTagsForAssetRegistry.Add(InTagToAdd[i]);
			bGlobalChanged = true;
		}
	}

	if (bSettingsChanged)
	{
		Settings->TryUpdateDefaultConfigFile();
	}

	return bGlobalChanged;
}

void UEUSS_MetaDataManager::RemoveTagFromAssetRegistry(const TArray<FName>& InTagToRemove)
{
	UAssetManagerSettings* Settings = GetMutableDefault<UAssetManagerSettings>();
	if (!Settings)
	{
		UE_LOG(LogMetaDataOfAssets, Error, TEXT("[%hs] : UAssetManagerSettings 无效"), __FUNCTION__);
		return;
	}

	bool bSettingsChanged = false;
	TSet<FName>& GlobalTagsForAssetRegistry = UObject::GetMetaDataTagsForAssetRegistry();

	for (int i = 0; i < InTagToRemove.Num(); ++i)
	{
		if (Settings->MetaDataTagsForAssetRegistry.Remove(InTagToRemove[i]) > 0)
		{
			bSettingsChanged = true;
		}

		GlobalTagsForAssetRegistry.Remove(InTagToRemove[i]);
	}
	
	if (bSettingsChanged)
	{
		Settings->TryUpdateDefaultConfigFile();
	}
}
