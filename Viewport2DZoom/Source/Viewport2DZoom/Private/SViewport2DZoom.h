#pragma once

#include "Engine/Texture2D.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class SViewport;

class SViewport2DZoom final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SViewport2DZoom) {}
        SLATE_EVENT(FSimpleDelegate, OnZoomChanged)
        SLATE_ATTRIBUTE(FText, RenderPercentage)
        SLATE_ARGUMENT(TWeakPtr<SWidget>, CinematicCanvas)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, const TSharedRef<SViewport>& InSourceViewport);

    void ZoomAt(const FGeometry& Geometry, const FVector2D& Anchor, float Steps);
    void PanBy(const FVector2D& Delta) { Pan += Delta; }
    void ResetView();
    float GetZoom() const { return Zoom; }
    bool IsAtOriginalFraming() const { return FMath::IsNearlyEqual(Zoom, 1.0f) && Pan.IsNearlyZero(); }
    void ToggleMirror() { bMirrored = !bMirrored; }
    bool IsMirrored() const { return bMirrored; }
    void SetGrayscale(bool bEnabled);
    bool IsGrayscale() const { return bGrayscale; }
    void SetModeWidgetsVisible(bool bVisible) { bModeWidgetsVisible = bVisible; }
    bool AreModeWidgetsVisible() const { return bModeWidgetsVisible; }

    void SetReferenceEnabled(bool bEnabled) { bReferenceEnabled = bEnabled; }
    bool IsReferenceEnabled() const { return bReferenceEnabled; }
    bool HasReference() const { return ReferenceTexture.IsValid(); }
    float GetReferenceOpacity() const { return ReferenceOpacity; }
    void SetReferenceOpacity(float Opacity);
    bool AdjustReferenceOpacity(float WheelDelta);
    void BrowseReference();
    void SetReference(UTexture2D* Texture);
    virtual FReply OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event) override;
    virtual FReply OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event) override;

    FSlateRenderTransform GetImageTransform(const FGeometry& Geometry) const;
    FVector2D GetImageOffset(const FGeometry& Geometry) const;

    virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    EVisibility GetDropVisibility() const;
    bool CanDropReference(const TSharedPtr<FDragDropOperation>& Operation) const;
    void LoadReferenceFile(const FString& Path);
    void UpdateReferenceBrush();
    void NotifyZoomChanged();
    EActiveTimerReturnType UpdateStatus(double CurrentTime, float DeltaTime);

    TWeakPtr<SViewport> SourceViewport;
    TWeakPtr<SWidget> CinematicCanvas;
    FSimpleDelegate OnZoomChanged;
    TAttribute<FText> RenderPercentage;
    TWeakPtr<FActiveTimerHandle> StatusTimer;
    double StatusFadeEnd = 0.0;
    bool bMirrored = false;
    bool bGrayscale = false;
    bool bModeWidgetsVisible = true;
    bool bReferenceEnabled = false;
    float ReferenceOpacity = 0.5f;
    TStrongObjectPtr<UTexture2D> ReferenceTexture;
    TStrongObjectPtr<UTexture2D> GrayscaleReferenceTexture;
    FSlateBrush ReferenceBrush;
    float Zoom = 1.0f;
    FVector2D Pan = FVector2D::ZeroVector;
};
