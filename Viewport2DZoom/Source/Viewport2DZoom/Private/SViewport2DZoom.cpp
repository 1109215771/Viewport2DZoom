#include "SViewport2DZoom.h"

#include "Brushes/SlateColorBrush.h"
#include "HAL/PlatformTime.h"
#include "Layout/Clipping.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/SViewport.h"

#define LOCTEXT_NAMESPACE "Viewport2DZoom"

namespace
{
    constexpr double StatusHoldSeconds = 2.5;
    constexpr double StatusFadeSeconds = 1.0;
}

void SViewport2DZoom::Construct(const FArguments& InArgs, const TSharedRef<SViewport>& InSourceViewport)
{
    SourceViewport = InSourceViewport;
    OnZoomChanged = InArgs._OnZoomChanged;
    RenderPercentage = InArgs._RenderPercentage;
    SetVisibility(EVisibility::HitTestInvisible);

    CinematicCanvas = InArgs._CinematicCanvas;
    SetClipping(CinematicCanvas.IsValid() ? EWidgetClipping::Inherit : EWidgetClipping::ClipToBoundsAlways);

    // Refresh the draw element when the source viewport reallocates its render target.
    ForceVolatile(true);
}

FVector2D SViewport2DZoom::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
    return FVector2D::ZeroVector;
}

int32 SViewport2DZoom::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
    int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    static const FSlateColorBrush BlackBrush(FLinearColor::Black);
    const TSharedPtr<SViewport> Source = SourceViewport.Pin();
    const TSharedPtr<SWidget> Canvas = CinematicCanvas.Pin();
    const FGeometry& ViewportGeometry = Canvas ? Canvas->GetPaintSpaceGeometry() : AllottedGeometry;
    // The fitted SViewport is the already-framed scene texture. Its geometry
    // defines the unscaled image, even when this widget paints in the outer overlay.
    const FGeometry& FrameGeometry = Canvas && Source ? Source->GetPaintSpaceGeometry() : AllottedGeometry;
    if (Canvas)
    {
        OutDrawElements.PushClip(FSlateClippingZone(ViewportGeometry));
    }
    FSlateDrawElement::MakeBox(OutDrawElements, LayerId, FrameGeometry.ToPaintGeometry(),
        &BlackBrush, ESlateDrawEffect::None, FLinearColor::Black);

    const TSharedPtr<ISlateViewport> Viewport = Source.IsValid() && !Source->ShouldRenderDirectly()
        ? Source->GetViewportInterface().Pin()
        : nullptr;
    if (Viewport.IsValid())
    {
        FSlateShaderResource* Texture = Viewport->GetViewportRenderTargetTexture();
        if (Texture && !Texture->Debug_IsDestroyed())
        {
            const FVector2D Size = FrameGeometry.GetLocalSize();
            const FPaintGeometry ImageGeometry = FrameGeometry.ToPaintGeometry(
                FVector2f(Size), FSlateLayoutTransform(), FSlateRenderTransform(Zoom, FVector2f(GetImageOffset(FrameGeometry))),
                FVector2f::ZeroVector);

            // Reuse the scene texture and the Level Editor viewport's Slate draw effects.
            FSlateDrawElement::MakeViewport(OutDrawElements, LayerId + 1, ImageGeometry, Viewport,
                ESlateDrawEffect::IgnoreTextureAlpha | ESlateDrawEffect::NoGamma | ESlateDrawEffect::NoBlending);
        }
    }

    const float Opacity = static_cast<float>(FMath::Clamp(
        (StatusFadeEnd - FPlatformTime::Seconds()) / StatusFadeSeconds, 0.0, 1.0));
    if (Opacity > 0.0f)
    {
        const FText ZoomStatus = FText::Format(LOCTEXT("Status", "{0}%"),
            FText::AsNumber(FMath::RoundToInt(Zoom * 100.0f)));
        const FText RenderValue = RenderPercentage.Get(FText::GetEmpty());
        const bool bShowRenderStatus = !RenderValue.IsEmpty();
        const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 9);
        const FLinearColor TextColor(1.0f, 1.0f, 1.0f, Opacity);
        FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
            ViewportGeometry.ToPaintGeometry(bShowRenderStatus ? FVector2f(144.0f, 40.0f) : FVector2f(59.0f, 24.0f),
                FSlateLayoutTransform(FVector2f(8.0f, 8.0f))),
            &BlackBrush, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.8f * Opacity));
        FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
            ViewportGeometry.ToOffsetPaintGeometry(FVector2f(15.0f, 12.0f)),
            ZoomStatus, Font, ESlateDrawEffect::None, TextColor);
        if (bShowRenderStatus)
        {
            FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
                ViewportGeometry.ToOffsetPaintGeometry(FVector2f(15.0f, 28.0f)),
                FText::Format(LOCTEXT("RenderStatus", "渲染百分比 {0}"), RenderValue),
                Font, ESlateDrawEffect::None, TextColor);
        }
    }
    if (Canvas)
    {
        OutDrawElements.PopClip();
    }
    return LayerId + 3;
}

FVector2D SViewport2DZoom::GetImageOffset(const FGeometry& Geometry) const
{
    const FVector2D Size = Geometry.GetLocalSize();
    return 0.5 * Size * (1.0 - Zoom) + Pan;
}

void SViewport2DZoom::ZoomAt(const FGeometry& Geometry, const FVector2D& Anchor, float Steps)
{
    const float NextZoom = FMath::Clamp(Zoom * FMath::Pow(1.2f, Steps), 0.1f, 32.0f);
    if (NextZoom == Zoom)
    {
        return;
    }
    const FVector2D ViewportSize = Geometry.GetLocalSize();
    const FVector2D AnchorFromCenter = Anchor - 0.5 * ViewportSize;

    // Keep the starting image point under the zoom anchor.
    Pan = AnchorFromCenter + (Pan - AnchorFromCenter) * (NextZoom / Zoom);
    Zoom = NextZoom;
    NotifyZoomChanged();
}

void SViewport2DZoom::ResetView()
{
    const bool bZoomChanged = Zoom != 1.0f;
    Zoom = 1.0f;
    Pan = FVector2D::ZeroVector;
    if (bZoomChanged)
    {
        NotifyZoomChanged();
    }
}

void SViewport2DZoom::NotifyZoomChanged()
{
    StatusFadeEnd = FPlatformTime::Seconds() + StatusHoldSeconds + StatusFadeSeconds;
    if (!StatusTimer.IsValid())
    {
        StatusTimer = RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SViewport2DZoom::UpdateStatus));
    }
    OnZoomChanged.ExecuteIfBound();
}

EActiveTimerReturnType SViewport2DZoom::UpdateStatus(double, float)
{
    if (FPlatformTime::Seconds() < StatusFadeEnd)
    {
        return EActiveTimerReturnType::Continue;
    }
    StatusTimer.Reset();
    return EActiveTimerReturnType::Stop;
}

#undef LOCTEXT_NAMESPACE
