#pragma once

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
    FVector2D GetImageOffset(const FGeometry& Geometry) const;

    virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    void NotifyZoomChanged();
    EActiveTimerReturnType UpdateStatus(double CurrentTime, float DeltaTime);

    TWeakPtr<SViewport> SourceViewport;
    TWeakPtr<SWidget> CinematicCanvas;
    FSimpleDelegate OnZoomChanged;
    TAttribute<FText> RenderPercentage;
    TWeakPtr<FActiveTimerHandle> StatusTimer;
    double StatusFadeEnd = 0.0;
    float Zoom = 1.0f;
    FVector2D Pan = FVector2D::ZeroVector;
};
