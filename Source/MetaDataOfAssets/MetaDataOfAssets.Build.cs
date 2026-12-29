// Copyright 2026 ljc. All rights reserved.

using UnrealBuildTool;

public class MetaDataOfAssets : ModuleRules
{
	public MetaDataOfAssets(ReadOnlyTargetRules Target) : base(Target)
	{
		// PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		
		PCHUsage = ModuleRules.PCHUsageMode.NoPCHs;
		OptimizeCode = CodeOptimization.Never;
		bUseUnity = false;

		// UE 5.5 之前的 ConcurrentLinearAllocator.h 没有 __has_feature 宏未定义的判断
		// 本插件直接关闭 ASan 以避开该分支
		var bNeedsAsan = Target.Version.MajorVersion == 5 && Target.Version.MinorVersion < 5;
		if (Target.Platform == UnrealTargetPlatform.Win64 && bNeedsAsan)
		{
			PublicDefinitions.Add("PLATFORM_HAS_ASAN_INCLUDE=0");
		}

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"Slate",
				"SlateCore",
				"Blutility",
				"UMG",
				"StructUtils",
				"DeveloperSettings",
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"InputCore",
				"UnrealEd",
				"Projects",
				"UMGEditor",
				"EditorSubsystem",
				"AssetRegistry",
				"Settings",
				"EditorScriptingUtilities",
				"StatusBar",
				"LevelEditor",
				"MainFrame",
			}
		);
	}
}
