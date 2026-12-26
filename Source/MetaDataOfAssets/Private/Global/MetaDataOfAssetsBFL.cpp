// Copyright 2026 ljc. All rights reserved.

#include "Global/MetaDataOfAssetsBFL.h"
#include "EditorAssetLibrary.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/ListView.h"


bool UMetaDataOfAssetsBFL::IsNameValid(const FString& InStr)
{
	if (InStr.IsEmpty()
		|| IsStringOutOfNameSize(InStr)
		|| FName(InStr).IsNone()
		|| !IsStringCharValid(InStr)) return false;

	return true;
}

bool UMetaDataOfAssetsBFL::IsStringOutOfNameSize(const FString& InStr)
{
	return InStr.Len() > NAME_SIZE - 1;
}

bool UMetaDataOfAssetsBFL::IsStringCharValid(const FString& InStr)
{
	// 遍历字符串
	for (const TCHAR Char : InStr)
	{
		// 有效字符为：大小写字母、数字、下划线
		const bool bIsUppercaseLetter = Char >= 'A' && Char <= 'Z';
		const bool bIsLowercaseLetter = Char >= 'a' && Char <= 'z';
		const bool bIsDigit = Char >= '0' && Char <= '9';
		const bool bIsUnderscore = Char == '_';

		if (!bIsUppercaseLetter &&
			!bIsLowercaseLetter &&
			!bIsDigit &&
			!bIsUnderscore)
		{
			return false;
		}
	}

	return true;
}

TArray<FName> UMetaDataOfAssetsBFL::CalcIntersectionOfMetaData(const TArray<UObject*>& InAssets)
{
	if (InAssets.IsEmpty()) return TArray<FName>();

	TSet<const UObject*> ExistAssets;
	ExistAssets.Reserve(InAssets.Num());

	// 最终交集的结果
	TSet<FName> Result;
	
	// 遍历资产
	for (UObject* Asset : InAssets)
	{
		if (!IsValid(Asset)) return TArray<FName>();

		// 资产已存在则跳过
		bool bAlreadyExist = false;
		ExistAssets.Add(Asset, &bAlreadyExist);
		if (bAlreadyExist) continue;

		// 获取资产的元数据标签值
		const TMap<FName, FString> MetadataTagValues = UEditorAssetLibrary::GetMetadataTagValues(Asset);
		
		// 如果 Result 为空，表示首次遍历
		if (Result.IsEmpty())
		{
			Result.Reserve(MetadataTagValues.Num());
			// 添加到 Result
			for (const TPair<FName, FString>& MetadataTag : MetadataTagValues)
			{
				Result.Add(MetadataTag.Key);
			}

			// 如果 Result 为空表示第一个资产就没有元数据，则交集一定为空
			if (Result.IsEmpty()) return TArray<FName>();
			continue;
		}

		// 遍历 Result
		for (auto It = Result.CreateIterator(); It; ++It)
		{
			// 如果当前遍历的资产的元数据中不包含 Result 中的标签则从 Result 中移除（表示交集中不应该包含该标签）
			if (!MetadataTagValues.Contains(*It))
			{
				It.RemoveCurrent();
			}
		}

		// 如果交集为空则直接返回
		if (Result.IsEmpty()) return TArray<FName>();
	}

	// TSet 转 TArray
	return Result.Array();
}

TMap<int32, UObject*> UMetaDataOfAssetsBFL::SortMapByKeyAsc(const TMap<int32, UObject*>& InSourceMap)
{
	TMap<int32, UObject*> Result = InSourceMap;
	Result.KeySort([](const int32 A, const int32 B)
	{
		return A < B;
	});
	
	return Result;
}

UUserWidget* UMetaDataOfAssetsBFL::GetEntryWidgetFromItem(const UListView* InListView, const UObject* InItem)
{
	return InListView->GetEntryWidgetFromItem(InItem);
}

TArray<FAssetData> UMetaDataOfAssetsBFL::GetAssetDataFromSoftObjectPaths(const TArray<FSoftObjectPath>& InPaths)
{
	TArray<FAssetData> Result;
	Result.Reserve(InPaths.Num());

	IAssetRegistry& AssetRegistry =
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

	for (const FSoftObjectPath& AssetPath : InPaths)
	{
		if (!AssetPath.IsValid())
		{
			continue;
		}

		// 获得 FAssetData，不加载资产
		const FAssetData AssetData = AssetRegistry.GetAssetByObjectPath(AssetPath);
		if (AssetData.IsValid())
		{
			Result.Add(AssetData);
		}
	}

	return Result;
}

void UMetaDataOfAssetsBFL::SortByAssetName(TArray<FAssetData>& Assets, EAssetRegistrySortOrder SortOrder)
{
	const auto Less = [](const FAssetData& Left, const FAssetData& Right)
	{
		return Left.AssetName.ToString() < Right.AssetName.ToString();
	};

	switch (SortOrder)
	{
	case EAssetRegistrySortOrder::Ascending:
		// 升序
		Assets.Sort(Less);
		break;
	case EAssetRegistrySortOrder::Descending:
		// 降序
		Assets.Sort([&Less](const FAssetData& Left, const FAssetData& Right)
		{
			return Less(Right, Left);
		});
		break;
	default:
		checkNoEntry();
		break;
	}
}
