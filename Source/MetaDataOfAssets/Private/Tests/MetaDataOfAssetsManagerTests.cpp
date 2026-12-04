// Copyright 2026 ljc. All rights reserved.

/**
 * 使用 powershell
 * cd "本插件根目录"
 * powershell -ExecutionPolicy Bypass -File .\Tests\RunTests.ps1 -EngineRoot "引擎的安装路径" -TestFilter "MetaDataOfAssets.Unit.Settings"
 */

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "EditorAssetLibrary.h"
#include "Engine/DataTable.h"
#include "MetaData/EUSS_MetaDataManager.h"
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
			Package->GetMetaData()->SetValue(Asset, Key, *Value);
		}

	private:
		UPackage* Package = nullptr;
		UObject* Asset = nullptr;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMetaDataOfAssetsNormalizeScanPathsTest,
	"MetaDataOfAssets.Unit.Settings.NormalizeScanPaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMetaDataOfAssetsNormalizeScanPathsTest::RunTest(const FString& Parameters)
{
	UEUSS_MetaDataManager* Manager =
		NewObject<UEUSS_MetaDataManager>(GetTransientPackage());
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
	const TArray<FScanDirectorySetting> DuplicateResult =
		Manager->GetNormalizedPathSettings(DuplicateSettings);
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
	const TArray<FScanDirectorySetting> NonRecursiveResult =
		Manager->GetNormalizedPathSettings(NonRecursiveSettings);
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
	UEUSS_MetaDataManager* Manager =
		NewObject<UEUSS_MetaDataManager>(GetTransientPackage());
	if (!Manager)
	{
		AddError(TEXT("创建 UEUSS_MetaDataManager 失败"));
		return false;
	}

	// 临时测试对象不是可保存的注册资产，忽略同步保存产生的预期日志
	AddExpectedErrorPlain(
		TEXT("SaveLoadedAsset failed: Asset is not registered"),
		EAutomationExpectedErrorFlags::Contains,
		0);
	AddExpectedErrorPlain(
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
	const TMap<FName, FString> Metadata =
		UEditorAssetLibrary::GetMetadataTagValues(Asset);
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

#endif // WITH_DEV_AUTOMATION_TESTS
