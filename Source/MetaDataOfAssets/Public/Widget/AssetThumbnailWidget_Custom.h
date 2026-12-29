// Copyright 2026 ljc. All rights reserved.

#pragma once

#include "AssetRegistry/AssetData.h"
#include "Components/Widget.h"
#include "AssetThumbnailWidget_Custom.generated.h"

class FAssetThumbnail;
class SBorder;
class SWidget;
struct FAssetThumbnailConfig;


UENUM(BlueprintType, meta = (DisplayName = "EThumbnailLabelType_Custom"))
enum class EThumbnailLabelType_BlueprintType_Custom : uint8
{
	// 类名
	ClassName,
	// 资产名
	AssetName,
	// 无标签
	NoLabel
};

UENUM(BlueprintType, meta = (DisplayName = "EThumbnailColorStripOrientation_Custom"))
enum class EThumbnailColorStripOrientation_BlueprintType_Custom : uint8
{
	// 资产类型颜色条显示在底部
	HorizontalBottomEdge,
	// 资产类型颜色条显示在右侧
	VerticalRightEdge,
};

DECLARE_DYNAMIC_DELEGATE_RetVal(FText, FGetHighlightTextDelegate_Custom);

/**
 * 参照 5.8 的 FAssetThumbnailWidgetSettings
 * 由于 FAssetThumbnailConfig 在蓝图中无法使用，所以使用 FAssetThumbnailWidgetSettings_Custom 给蓝图配置
 */
USTRUCT(BlueprintType)
struct FAssetThumbnailWidgetSettings_Custom
{
	GENERATED_BODY()
	
	// 强制使用该资产类型的通用缩略图
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	bool bForceGenericThumbnail = false;
	
	// 是否允许在缩略图顶部显示 Hint 文本
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	bool bAllowHintText = false;
	
	// 鼠标悬停时是否让 FAssetThumbnail 进入实时渲染模式
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	bool bAllowRealTimeOnHovered = false;
	
	// 是否请求资产类型自己的缩略图覆盖层
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	bool bAllowAssetSpecificThumbnailOverlay = false;
	
	// 缩略图标签，影响 Hint 文本
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	EThumbnailLabelType_BlueprintType_Custom ThumbnailLabel = EThumbnailLabelType_BlueprintType_Custom::NoLabel;
	
	// 指定标签或 Hint 中需要高亮的文本
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	FGetHighlightTextDelegate_Custom HighlightedTextDelegate;
	
	// Hint 文本的颜色和不透明度
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom", meta = (EditCondition = "bAllowHintText", EditConditionHides))
	FLinearColor HintColorAndOpacity = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

	// 是否覆盖资产类型颜色条的颜色
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	bool bOverrideAssetTypeColor = false;
	
	// 覆盖的资产类型颜色条的颜色
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom", meta = (EditCondition = "bOverrideAssetTypeColor", EditConditionHides))
	FLinearColor AssetTypeColorOverride = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

	// 内边距
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	FMargin Padding;

	// 通用缩略图的尺寸
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	int32 GenericThumbnailSize = 64;
	
	// 资产类型颜色条的显示方向
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	EThumbnailColorStripOrientation_BlueprintType_Custom ColorStripOrientation = EThumbnailColorStripOrientation_BlueprintType_Custom::HorizontalBottomEdge;

	// FAssetThumbnailWidgetSettings_Custom 转换为 FAssetThumbnailConfig
	FAssetThumbnailConfig ToThumbnailConfig() const;

	FAssetThumbnailWidgetSettings_Custom() = default;
	FAssetThumbnailWidgetSettings_Custom(const FAssetThumbnailWidgetSettings_Custom&) = default;
	FAssetThumbnailWidgetSettings_Custom& operator=(const FAssetThumbnailWidgetSettings_Custom&) = default;
	FAssetThumbnailWidgetSettings_Custom(FAssetThumbnailWidgetSettings_Custom&&) = default;
	FAssetThumbnailWidgetSettings_Custom& operator=(FAssetThumbnailWidgetSettings_Custom&&) = default;
};


/**
 * 5.1 ~ 5.2 版本没有 AssetThumbnailWidget，所以参照 5.8 的 UAssetThumbnailWidget 的实现自定义了 AssetThumbnailWidget
 */
UCLASS(BlueprintType, meta = (DisplayName = "Asset Thumbnail Widget Custom"))
class METADATAOFASSETS_API UAssetThumbnailWidget_Custom : public UWidget
{
	GENERATED_BODY()

public:
	
	UAssetThumbnailWidget_Custom(const FObjectInitializer& ObjectInitializer);

	// 设置要显示缩略图的资产
	UFUNCTION(BlueprintCallable, Category = "MetaDataOfAssets")
	void SetAssetByObject(UObject* InAsset);
	
	// 设置缩略图尺寸
	UPROPERTY(EditAnywhere, Category = "Custom",
		meta = (ClampMin = "1", ClampMax = "1024"))
	FIntPoint Resolution = { 64, 64};
	
	// 缩略图配置
	UPROPERTY(EditAnywhere, Category = "Custom")
	FAssetThumbnailWidgetSettings_Custom ThumbnailSettings;

// Begin UWidget Interface
	// 当 Resolution 属性发生变化时，更新缩略图
	virtual void SynchronizeProperties() override;
	// 释放 TSharedPtr
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	// UMG 面板中的分类名
	virtual const FText GetPaletteCategory() override;

protected:
	
	virtual TSharedRef<SWidget> RebuildWidget() override;
// End UWidget Interface

private:

	FAssetData AssetToShow;
	TSharedPtr<FAssetThumbnail> ThumbnailRenderer;
	TSharedPtr<SBorder> DisplayedWidget;
	
	// 更新缩略图
	void UpdateNativeAssetThumbnailWidget();
};
