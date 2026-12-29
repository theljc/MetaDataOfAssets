// Copyright 2026 ljc. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Runtime/Launch/Resources/Version.h"


// 判断 UE 版本是否大于等于指定版本
#define METADATAOFASSETS_ENGINE_VERSION_AT_LEAST(Major, Minor) \
	((ENGINE_MAJOR_VERSION > (Major)) || (ENGINE_MAJOR_VERSION == (Major) && ENGINE_MINOR_VERSION >= (Minor)))


class UEUSS_MetaDataManager;
class UEUSS_WidgetManager;


namespace MetaDataOfAssetsGlobal
{
	// 自定义控制台命令
	inline const TCHAR* GetEnableDebugConsoleCommand()
	{
		return TEXT("MetaDataOfAssets.EnableDebug");
	}

	inline const TCHAR* GetDisableDebugConsoleCommand()
	{
		return TEXT("MetaDataOfAssets.DisableDebug");
	}
	
	UEUSS_WidgetManager* GetWidgetManagerSafe();
	UEUSS_MetaDataManager* GetMetaDataManagerSafe();
	
}
