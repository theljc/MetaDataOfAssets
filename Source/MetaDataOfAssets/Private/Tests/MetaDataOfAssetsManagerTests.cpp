// Copyright 2026 ljc. All rights reserved.

/**
 * 使用方法参照 "MetaDataOfAssets\Tests\AutomationTest\README.md"
 */

#include "Misc/AutomationTest.h"
#include "Runtime/Launch/Resources/Version.h"

// 判断 UE 版本是否大于等于指定版本
#define METADATAOFASSETS_ENGINE_VERSION_AT_LEAST(Major, Minor) \
	((ENGINE_MAJOR_VERSION > (Major)) || (ENGINE_MAJOR_VERSION == (Major) && ENGINE_MINOR_VERSION >= (Minor)))

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetRegistry/AssetData.h"
#include "EditorAssetLibrary.h"
#include "Engine/AssetManagerSettings.h"
#include "Engine/DataTable.h"
#include "Manager/EUSS_MetaDataManager.h"
#include "Settings/MetaDataOfAssetsSettings.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

namespace MetaDataOfAssetsTest
{
	FScanDirectorySetting MakeScanSetting(const TCHAR* Path, const bool bRecursive)
	{
		FScanDirectorySetting Setting;
		Setting.Directory.Path = Path;
		Setting.bRecursive = bRecursive;
		return Setting;
	}

	class FTransientMetadataAsset
	{
	public:
		FTransientMetadataAsset()
		{
			const FString PackageName = FString::Printf(
				TEXT("/Temp/MetaDataOfAssetsManagerTests/%s"),
				*FGuid::NewGuid().ToString(EGuidFormats::Digits));
			Package = CreatePackage(*PackageName);
			Package->SetFlags(RF_Transient);

			Asset = NewObject<UDataTable>(
				Package,
				MakeUniqueObjectName(
					Package,
					UDataTable::StaticClass(),
					TEXT("TestAsset")),
				RF_Transient);
		}

		~FTransientMetadataAsset()
		{
			if (Package)
			{
				Package->MarkAsGarbage();
			}
		}

		UObject* GetAsset() const
		{
			return Asset;
		}

		void SetMetadata(const FName Key, const FString& Value)
		{
#if METADATAOFASSETS_ENGINE_VERSION_AT_LEAST(5, 6)
			Package->GetMetaData().SetValue(Asset, Key, *Value);
#else
			Package->GetMetaData()->SetValue(Asset, Key, *Value);
#endif
		}

	private:
		UPackage* Package = nullptr;
		UObject* Asset = nullptr;
	};

	class FAssetManagerMetadataTagsSnapshot
	{
	public:
		FAssetManagerMetadataTagsSnapshot()
			: Settings(GetMutableDefault<UAssetManagerSettings>())
			, OriginalGlobalTags(UObject::GetMetaDataTagsForAssetRegistry())
		{
			if (Settings)
			{
				OriginalSettingsTags = Settings->MetaDataTagsForAssetRegistry;
			}
		}

		~FAssetManagerMetadataTagsSnapshot()
		{
			if (Settings)
			{
				Settings->MetaDataTagsForAssetRegistry = OriginalSettingsTags;
				Settings->TryUpdateDefaultConfigFile();
			}

			UObject::GetMetaDataTagsForAssetRegistry() = OriginalGlobalTags;
		}

	private:
		UAssetManagerSettings* Settings = nullptr;
		TSet<FName> OriginalSettingsTags;
		TSet<FName> OriginalGlobalTags;
	};
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMetaDataOfAssetsNormalizeScanPathsTest,
	"MetaDataOfAssets.Unit.Settings.NormalizeScanPaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMetaDataOfAssetsNormalizeScanPathsTest::RunTest(const FString& Parameters)
{
	UEUSS_MetaDataManager* Manager = NewObject<UEUSS_MetaDataManager>(GetTransientPackage());
	if (!Manager)
	{
		AddError(TEXT("创建 UEUSS_MetaDataManager 失败"));
		return false;
	}

	TArray<FScanDirectorySetting> DuplicateSettings;
	DuplicateSettings.Add(MetaDataOfAssetsTest::MakeScanSetting(
		TEXT("/Game/MetaDataOfAssetsTests"),
		false));
	DuplicateSettings.Add(MetaDataOfAssetsTest::MakeScanSetting(
		TEXT("/game/metadataofassetstests/"),
		true));
	DuplicateSettings.Add(MetaDataOfAssetsTest::MakeScanSetting(
		TEXT("/Game/MetaDataOfAssetsTests/Nested"),
		false));

	// 测试三个路径
	const TArray<FScanDirectorySetting> DuplicateResult = Manager->GetNormalizedPathSettings(DuplicateSettings);
	TestEqual(
		TEXT("重复路径需要被合并为一个有效的扫描根目录"),
		DuplicateResult.Num(),
		1);
	if (DuplicateResult.Num() == 1)
	{
		// 测试合并后的路径、递归是否正确
		TestTrue(
			TEXT("合并重复路径时，递归应该被设置"),
			DuplicateResult[0].bRecursive);
		TestEqual(
			TEXT("规范化路径时，路径应该是 /Game/MetaDataOfAssetsTests"),
			DuplicateResult[0].Directory.Path,
			FString(TEXT("/Game/MetaDataOfAssetsTests")));
	}

	TArray<FScanDirectorySetting> NonRecursiveSettings;
	NonRecursiveSettings.Add(MetaDataOfAssetsTest::MakeScanSetting(
		TEXT("/Game/MetaDataOfAssetsTests"),
		false));
	NonRecursiveSettings.Add(MetaDataOfAssetsTest::MakeScanSetting(
		TEXT("/Game/MetaDataOfAssetsTests/Nested"),
		false));

	// 测试两个非递归路径
	const TArray<FScanDirectorySetting> NonRecursiveResult = Manager->GetNormalizedPathSettings(NonRecursiveSettings);
	TestEqual(
		TEXT("非递归父目录不应该覆盖子目录"),
		NonRecursiveResult.Num(),
		2);

	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMetaDataOfAssetsMetaDataTest,
	"MetaDataOfAssets.Unit.MetaData.AddAndModify",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMetaDataOfAssetsMetaDataTest::RunTest(const FString& Parameters)
{
	UEUSS_MetaDataManager* Manager = NewObject<UEUSS_MetaDataManager>(GetTransientPackage());
	if (!Manager)
	{
		AddError(TEXT("创建 UEUSS_MetaDataManager 失败"));
		return false;
	}

	// 临时测试对象不是可保存的注册资产，忽略同步保存产生的预期日志
	AddExpectedError(
		TEXT("SaveLoadedAsset failed: Asset is not registered"),
		EAutomationExpectedErrorFlags::Contains,
		0);
	AddExpectedError(
		TEXT("资产保存失败"),
		EAutomationExpectedErrorFlags::Contains,
		0);

	MetaDataOfAssetsTest::FTransientMetadataAsset TestAsset;
	UObject* Asset = TestAsset.GetAsset();
	if (!IsValid(Asset))
	{
		AddError(TEXT("创建测试资产失败"));
		return false;
	}

	TestAsset.SetMetadata(TEXT("Same"), TEXT("Value"));
	Manager->AddMetaData(
		Asset,
		TArray<FName>{ TEXT("Same") },
		TArray<FString>{ TEXT("Value") });
	TestEqual(
		TEXT("添加相同键值后应保持原值"),
		UEditorAssetLibrary::GetMetadataTag(Asset, TEXT("Same")),
		FString(TEXT("Value")));

	Manager->AddMetaData(
		Asset,
		TArray<FName>{ TEXT("Same") },
		TArray<FString>{ TEXT("Changed") });
	TestEqual(
		TEXT("添加已存在键的新值时应覆盖旧值"),
		UEditorAssetLibrary::GetMetadataTag(Asset, TEXT("Same")),
		FString(TEXT("Changed")));

	Manager->ModifyMetaData(
		Asset,
		TArray<FName>{ TEXT("Missing") },
		TArray<FString>{ TEXT("NewValue") });
	TestFalse(
		TEXT("修改不存在的键时不应创建新键"),
		UEditorAssetLibrary::GetMetadataTagValues(Asset).Contains(
			TEXT("Missing")));

	Manager->ModifyMetaData(
		Asset,
		TArray<FName>{ TEXT("Same") },
		TArray<FString>{ TEXT("Changed") });
	TestEqual(
		TEXT("修改相同值后应保持原值"),
		UEditorAssetLibrary::GetMetadataTag(Asset, TEXT("Same")),
		FString(TEXT("Changed")));

	Manager->ModifyMetaData(
		Asset,
		TArray<FName>{ TEXT("Same") },
		TArray<FString>{ TEXT("Modified") });
	TestEqual(
		TEXT("修改已存在键的不同值时应更新"),
		UEditorAssetLibrary::GetMetadataTag(Asset, TEXT("Same")),
		FString(TEXT("Modified")));

	TestAsset.SetMetadata(TEXT("Empty"), TEXT(""));
	Manager->ModifyMetaData(
		Asset,
		TArray<FName>{ TEXT("Empty") },
		TArray<FString>{ TEXT("Filled") });
	TestEqual(
		TEXT("修改已存在的空值键时应更新"),
		UEditorAssetLibrary::GetMetadataTag(Asset, TEXT("Empty")),
		FString(TEXT("Filled")));

	Manager->AddMetaData(
		Asset,
		TArray<FName>{ TEXT("NewEmpty") },
		TArray<FString>{ TEXT("") });
	const TMap<FName, FString> Metadata = UEditorAssetLibrary::GetMetadataTagValues(Asset);
	TestTrue(
		TEXT("添加不存在键的空值时应创建新键"),
		Metadata.Contains(TEXT("NewEmpty")));
	if (const FString* NewEmptyValue = Metadata.Find(TEXT("NewEmpty")))
	{
		TestTrue(
			TEXT("新增键的值应为空字符串"),
			NewEmptyValue->IsEmpty());
	}

	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMetaDataOfAssetsAssetRegistryTagRepairTest,
	"MetaDataOfAssets.Unit.MetaData.AssetRegistryTagRepair",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMetaDataOfAssetsAssetRegistryTagRepairTest::RunTest(
	const FString& Parameters)
{
	MetaDataOfAssetsTest::FAssetManagerMetadataTagsSnapshot TagsSnapshot;
	UAssetManagerSettings* Settings = GetMutableDefault<UAssetManagerSettings>();
	if (!Settings)
	{
		AddError(TEXT("UAssetManagerSettings 无效"));
		return false;
	}
	
	UEUSS_MetaDataManager* Manager = NewObject<UEUSS_MetaDataManager>(GetTransientPackage());
	if (!Manager)
	{
		AddError(TEXT("创建 UEUSS_MetaDataManager 失败"));
		return false;
	}
	
	// 临时测试对象不是可保存的注册资产，忽略同步保存产生的预期日志
	AddExpectedError(
		TEXT("SaveLoadedAsset failed: Asset is not registered"),
		EAutomationExpectedErrorFlags::Contains,
		0);
	AddExpectedError(
		TEXT("资产保存失败"),
		EAutomationExpectedErrorFlags::Contains,
		0);
	
	Manager->bAllowManageAssetRegistryTagsDelete = false;

	MetaDataOfAssetsTest::FTransientMetadataAsset TestAsset;
	UObject* Asset = TestAsset.GetAsset();
	if (!IsValid(Asset))
	{
		AddError(TEXT("创建测试资产失败"));
		return false;
	}

	const FString GuidString = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FName MetadataTag(*FString::Printf(TEXT("MetaDataOfAssets_Test_%s"), *GuidString));
	const FName ManualTag(*FString::Printf(TEXT("MetaDataOfAssets_Manual_%s"), *GuidString));

	TestAsset.SetMetadata(MetadataTag, TEXT("Value"));

	// 模拟用户手动添加的 Tag，同步时不能删除
	Settings->MetaDataTagsForAssetRegistry.Add(ManualTag);
	UObject::GetMetaDataTagsForAssetRegistry().Add(ManualTag);

	// 第一次同步注册元数据对应的 Tag
	Manager->SyncAsset(Asset);
	TestTrue(
		TEXT("首次同步应注册元数据 Tag"),
		Settings->MetaDataTagsForAssetRegistry.Contains(MetadataTag));
	TestTrue(
		TEXT("首次同步应更新全局 Tag 集合"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(MetadataTag));

	// 模拟用户从编辑器设置和全局集合中手动移除 Tag
	Settings->MetaDataTagsForAssetRegistry.Remove(MetadataTag);
	UObject::GetMetaDataTagsForAssetRegistry().Remove(MetadataTag);

	// 对象元数据没变，再次同步也应补齐缺失的 Tag
	Manager->SyncAsset(Asset);
	TestTrue(
		TEXT("再次同步应恢复被手动移除的元数据 Tag"),
		Settings->MetaDataTagsForAssetRegistry.Contains(MetadataTag));
	TestTrue(
		TEXT("再次同步应恢复全局集合中的元数据 Tag"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(MetadataTag));
	TestTrue(
		TEXT("同步不应删除用户手动添加的设置 Tag"),
		Settings->MetaDataTagsForAssetRegistry.Contains(ManualTag));
	TestTrue(
		TEXT("同步不应删除用户手动添加的全局 Tag"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(ManualTag));

	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMetaDataOfAssetsAssetRegistryTagReferenceCountTest,
	"MetaDataOfAssets.Unit.MetaData.AssetRegistryTagReferenceCount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMetaDataOfAssetsAssetRegistryTagReferenceCountTest::RunTest(
	const FString& Parameters)
{
	MetaDataOfAssetsTest::FAssetManagerMetadataTagsSnapshot TagsSnapshot;
	UAssetManagerSettings* Settings = GetMutableDefault<UAssetManagerSettings>();
	if (!Settings)
	{
		AddError(TEXT("UAssetManagerSettings 无效"));
		return false;
	}

	UEUSS_MetaDataManager* Manager = NewObject<UEUSS_MetaDataManager>(GetTransientPackage());
	if (!Manager)
	{
		AddError(TEXT("创建 UEUSS_MetaDataManager 失败"));
		return false;
	}

	// 临时测试对象不是可保存的注册资产，忽略同步保存产生的预期日志
	AddExpectedError(
		TEXT("SaveLoadedAsset failed: Asset is not registered"),
		EAutomationExpectedErrorFlags::Contains,
		0);
	AddExpectedError(
		TEXT("资产保存失败"),
		EAutomationExpectedErrorFlags::Contains,
		0);

	Manager->bAllowManageAssetRegistryTagsDelete = true;

	MetaDataOfAssetsTest::FTransientMetadataAsset TestAsset1;
	MetaDataOfAssetsTest::FTransientMetadataAsset TestAsset2;
	UObject* Asset1 = TestAsset1.GetAsset();
	UObject* Asset2 = TestAsset2.GetAsset();
	if (!IsValid(Asset1) || !IsValid(Asset2))
	{
		AddError(TEXT("创建测试资产失败"));
		return false;
	}

	const FString GuidString = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FName SharedTag(*FString::Printf(TEXT("MetaDataOfAssets_Shared_%s"), *GuidString));
	const FName RepeatedSyncTag(*FString::Printf(TEXT("MetaDataOfAssets_RepeatedSync_%s"), *GuidString));
	const FName SecondAssetOnlyTag(*FString::Printf(TEXT("MetaDataOfAssets_SecondOnly_%s"), *GuidString));
	const FName ManualTag(*FString::Printf(TEXT("MetaDataOfAssets_Manual_%s"), *GuidString));

	TestAsset1.SetMetadata(SharedTag, TEXT("SharedValue1"));
	TestAsset1.SetMetadata(RepeatedSyncTag, TEXT("Value"));
	TestAsset2.SetMetadata(SharedTag, TEXT("SharedValue2"));
	TestAsset2.SetMetadata(SecondAssetOnlyTag, TEXT("Value"));

	// 模拟用户手动添加的 Tag，不应被引用计数逻辑删除
	Settings->MetaDataTagsForAssetRegistry.Add(ManualTag);
	UObject::GetMetaDataTagsForAssetRegistry().Add(ManualTag);

	// 同一资产重复同步不应重复增加引用计数
	Manager->SyncAsset(Asset1);
	Manager->SyncAsset(Asset1);
	Manager->SyncAsset(Asset2);

	TestTrue(
		TEXT("首次同步应注册共享元数据 Tag"),
		Settings->MetaDataTagsForAssetRegistry.Contains(SharedTag));
	TestTrue(
		TEXT("首次同步应注册测试资产 1 的独占 Tag"),
		Settings->MetaDataTagsForAssetRegistry.Contains(RepeatedSyncTag));
	TestTrue(
		TEXT("首次同步应注册测试资产 2 的独占 Tag"),
		Settings->MetaDataTagsForAssetRegistry.Contains(SecondAssetOnlyTag));

	// 测试资产 1 的独占 Tag 只引用计数一次，即使该资产被同步了两次
	Manager->DeleteMetaData(
		Asset1,
		TArray<FName>{ RepeatedSyncTag });
	TestFalse(
		TEXT("独占 Tag 移除后应从项目设置中删除"),
		Settings->MetaDataTagsForAssetRegistry.Contains(RepeatedSyncTag));
	TestFalse(
		TEXT("独占 Tag 移除后应从全局 Tag 集合中删除"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(RepeatedSyncTag));

	// 共享 Tag 仍有测试资产 2 使用，移除测试资产 1 后不能删除
	Manager->DeleteMetaData(
		Asset1,
		TArray<FName>{ SharedTag });
	TestTrue(
		TEXT("共享 Tag 尚有其他资产使用时不能从项目设置中删除"),
		Settings->MetaDataTagsForAssetRegistry.Contains(SharedTag));
	TestTrue(
		TEXT("共享 Tag 尚有其他资产使用时不能从全局 Tag 集合中删除"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(SharedTag));

	// 最后一个使用共享 Tag 的资产移除后，Tag 才应被删除
	Manager->DeleteMetaData(
		Asset2,
		TArray<FName>{ SharedTag });
	TestFalse(
		TEXT("共享 Tag 的引用计数归零后应从项目设置中删除"),
		Settings->MetaDataTagsForAssetRegistry.Contains(SharedTag));
	TestFalse(
		TEXT("共享 Tag 的引用计数归零后应从全局 Tag 集合中删除"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(SharedTag));

	// 资产删除时也要清理它持有的引用计数
	Manager->OnAssetRemoved(FAssetData(Asset2));
	TestFalse(
		TEXT("资产删除后其独占 Tag 应从项目设置中删除"),
		Settings->MetaDataTagsForAssetRegistry.Contains(SecondAssetOnlyTag));
	TestFalse(
		TEXT("资产删除后其独占 Tag 应从全局 Tag 集合中删除"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(SecondAssetOnlyTag));

	// 用户手动添加的 Tag 不参与引用计数，任何清理流程都不应删除
	TestTrue(
		TEXT("引用计数清理不应删除用户手动添加的项目设置 Tag"),
		Settings->MetaDataTagsForAssetRegistry.Contains(ManualTag));
	TestTrue(
		TEXT("引用计数清理不应删除用户手动添加的全局 Tag"),
		UObject::GetMetaDataTagsForAssetRegistry().Contains(ManualTag));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
