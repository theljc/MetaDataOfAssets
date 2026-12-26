// Copyright 2026 ljc. All rights reserved.

#include "Widget/AssetThumbnailWidget_Custom.h"
#include "AssetThumbnail.h"
#include "Styling/AppStyle.h"
#include "ThumbnailRendering/ThumbnailManager.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"


#define LOCTEXT_NAMESPACE "MetaDataOfAssets"

FAssetThumbnailConfig FAssetThumbnailWidgetSettings_Custom::ToThumbnailConfig() const
{
	FAssetThumbnailConfig Result;
	Result.bForceGenericThumbnail				= bForceGenericThumbnail;
	Result.bAllowHintText						= bAllowHintText;
	Result.bAllowRealTimeOnHovered				= bAllowRealTimeOnHovered;
	Result.bAllowAssetSpecificThumbnailOverlay	= bAllowAssetSpecificThumbnailOverlay;
	Result.ThumbnailLabel						= static_cast<EThumbnailLabel::Type>(ThumbnailLabel);
	Result.HighlightedText						= TAttribute<FText>::CreateLambda([Delegate = HighlightedTextDelegate]()
	{
		return Delegate.IsBound() ? Delegate.Execute() : FText::GetEmpty();
	});
	Result.HintColorAndOpacity					= HintColorAndOpacity;
	Result.AssetTypeColorOverride				= bOverrideAssetTypeColor ? AssetTypeColorOverride : TOptional<FLinearColor>();
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	Result.Padding								= Padding;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	Result.GenericThumbnailSize					= GenericThumbnailSize;
	Result.ColorStripOrientation				= static_cast<EThumbnailColorStripOrientation>(ColorStripOrientation);
	return Result;
}

UAssetThumbnailWidget_Custom::UAssetThumbnailWidget_Custom(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UAssetThumbnailWidget_Custom::SetAssetByObject(UObject* InAsset)
{
	AssetToShow = InAsset;
	UpdateNativeAssetThumbnailWidget();
}

void UAssetThumbnailWidget_Custom::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	
	UpdateNativeAssetThumbnailWidget();
}

void UAssetThumbnailWidget_Custom::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);

	DisplayedWidget.Reset();
	ThumbnailRenderer.Reset();
}

TSharedRef<SWidget> UAssetThumbnailWidget_Custom::RebuildWidget()
{
	DisplayedWidget = SNew(SBorder)
			.Padding(0.0f)
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Fill)
			.BorderImage(FAppStyle::GetBrush("NoBorder"));
	
	UpdateNativeAssetThumbnailWidget();
	return DisplayedWidget.ToSharedRef();
}

const FText UAssetThumbnailWidget_Custom::GetPaletteCategory()
{
	return LOCTEXT("PaletteCategory", "MetaData Of Assets");
}

void UAssetThumbnailWidget_Custom::UpdateNativeAssetThumbnailWidget()
{
	if (!DisplayedWidget)
	{
		return;
	}

	// 判断是否需要重新创建 FAssetThumbnail 对象
	const bool bCreateNewThumbnailRenderer = AssetToShow.IsValid() && (!ThumbnailRenderer || ThumbnailRenderer->GetSize() != Resolution);
	if (bCreateNewThumbnailRenderer)
	{
		ThumbnailRenderer = MakeShared<FAssetThumbnail>(
			AssetToShow,
			FMath::Clamp(Resolution.X, 1, 1024),
			FMath::Clamp(Resolution.Y, 1, 1024),
			UThumbnailManager::Get().GetSharedThumbnailPool());
	}
	else if (ThumbnailRenderer && (AssetToShow.IsValid() && ThumbnailRenderer->GetAssetData() != AssetToShow))
	{
		ThumbnailRenderer->SetAsset(AssetToShow);
	}

	// 缩略图有效则显示，无效则构建 STextBlock 并显示提示文本
	if (ThumbnailRenderer)
	{
		DisplayedWidget->SetContent(
			ThumbnailRenderer->MakeThumbnailWidget(
				ThumbnailSettings.ToThumbnailConfig()));
	}
	else
	{
		DisplayedWidget->SetContent(SNew(STextBlock).Text(LOCTEXT("NoAssetData", "Call SetAssetByObject")));
	}
	
}

#undef LOCTEXT_NAMESPACE
