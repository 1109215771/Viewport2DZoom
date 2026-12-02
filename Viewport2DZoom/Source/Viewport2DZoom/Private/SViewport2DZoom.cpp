#include "SViewport2DZoom.h"

#include "Brushes/SlateColorBrush.h"
#include "ColorManagement/ColorManagementDefines.h"
#include "DesktopPlatformModule.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "IDesktopPlatform.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Layout/Clipping.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/SViewport.h"

#define LOCTEXT_NAMESPACE "Viewport2DZoom"

namespace
{
    constexpr double StatusHoldSeconds = 2.5;
    constexpr double StatusFadeSeconds = 1.0;

    UTexture2D* MakeGrayscaleTexture(const FImage& Image)
    {
        FImage LinearImage;
        Image.CopyTo(LinearImage, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
        for (FLinearColor& Pixel : LinearImage.AsRGBA32F())
        {
            const float Luminance = Pixel.GetLuminance();
            Pixel.R = Luminance;
            Pixel.G = Luminance;
            Pixel.B = Luminance;
        }
        FImage DisplayImage;
        LinearImage.CopyTo(DisplayImage, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
        return FImageUtils::CreateTexture2DFromImage(DisplayImage);
    }
}

void SViewport2DZoom::Construct(const FArguments& InArgs, const TSharedRef<SViewport>& InSourceViewport)
{
    SourceViewport = InSourceViewport;
    OnZoomChanged = InArgs._OnZoomChanged;
    RenderPercentage = InArgs._RenderPercentage;
    SetVisibility(TAttribute<EVisibility>::CreateSP(this, &SViewport2DZoom::GetDropVisibility));
    ReferenceBrush.DrawAs = ESlateBrushDrawType::Image;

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
                FVector2f(Size), FSlateLayoutTransform(), GetImageTransform(FrameGeometry),
                FVector2f::ZeroVector);

            // Reuse the scene texture and the Level Editor viewport's Slate draw effects.
            FSlateDrawElement::MakeViewport(OutDrawElements, LayerId + 1, ImageGeometry, Viewport,
                ESlateDrawEffect::IgnoreTextureAlpha | ESlateDrawEffect::NoGamma | ESlateDrawEffect::NoBlending);
        }
    }

    if (bReferenceEnabled && ReferenceTexture.IsValid() && ReferenceOpacity > 0.0f)
    {
        const FVector2f TextureSize(ReferenceTexture->GetSizeX(), ReferenceTexture->GetSizeY());
        const FVector2f FrameSize(FrameGeometry.GetLocalSize());
        if (TextureSize.X > 0.0f && TextureSize.Y > 0.0f && FrameSize.X > 0.0f && FrameSize.Y > 0.0f)
        {
            const float Fit = FMath::Min(FrameSize.X / TextureSize.X, FrameSize.Y / TextureSize.Y);
            const FVector2f ReferenceSize = TextureSize * Fit;
            const FGeometry ImageGeometry = FrameGeometry.MakeChild(
                FrameSize, FSlateLayoutTransform(), GetImageTransform(FrameGeometry), FVector2f::ZeroVector);
            FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
                ImageGeometry.ToPaintGeometry(ReferenceSize, FSlateLayoutTransform((FrameSize - ReferenceSize) * 0.5f)),
                &ReferenceBrush, ESlateDrawEffect::None, FLinearColor(1.0f, 1.0f, 1.0f, ReferenceOpacity));
        }
    }

    const float Opacity = static_cast<float>(FMath::Clamp(
        (StatusFadeEnd - FPlatformTime::Seconds()) / StatusFadeSeconds, 0.0, 1.0));
    if (Opacity > 0.0f)
    {
        const FText ZoomStatus = FText::Format(LOCTEXT("Status", "{0}%"),
            FText::AsNumber(FMath::RoundToInt(Zoom * 100.0f)));
        const FText RenderValue = RenderPercentage.Get(FText::GetEmpty());
        const FText RenderStatus = RenderValue.IsEmpty() ? FText::GetEmpty()
            : FText::Format(LOCTEXT("RenderStatus", "渲染百分比 {0}"), RenderValue);
        const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 9);
        const auto FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const FVector2f ZoomSize(FontMeasure->Measure(ZoomStatus, Font));
        const FVector2f RenderSize = RenderStatus.IsEmpty() ? FVector2f::ZeroVector
            : FVector2f(FontMeasure->Measure(RenderStatus, Font));
        const FVector2f BoxOffset(8.0f, 8.0f);
        const FVector2f Padding(4.0f, 2.0f);
        const float LineGap = RenderStatus.IsEmpty() ? 0.0f : 2.0f;
        const FVector2f BoxSize = FVector2f(FMath::Max(ZoomSize.X, RenderSize.X),
            ZoomSize.Y + LineGap + RenderSize.Y) + 2.0f * Padding;
        const FVector2f TextOffset = BoxOffset + Padding;
        const FLinearColor TextColor(1.0f, 1.0f, 1.0f, Opacity);
        FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3,
            ViewportGeometry.ToPaintGeometry(BoxSize, FSlateLayoutTransform(BoxOffset)),
            &BlackBrush, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.4f * Opacity));
        FSlateDrawElement::MakeText(OutDrawElements, LayerId + 4,
            ViewportGeometry.ToOffsetPaintGeometry(TextOffset),
            ZoomStatus, Font, ESlateDrawEffect::None, TextColor);
        if (!RenderStatus.IsEmpty())
        {
            FSlateDrawElement::MakeText(OutDrawElements, LayerId + 4,
                ViewportGeometry.ToOffsetPaintGeometry(TextOffset + FVector2f(0.0f, ZoomSize.Y + LineGap)),
                RenderStatus,
                Font, ESlateDrawEffect::None, TextColor);
        }
    }
    if (Canvas)
    {
        OutDrawElements.PopClip();
    }
    return LayerId + 4;
}

void SViewport2DZoom::SetGrayscale(bool bEnabled)
{
    bGrayscale = bEnabled;
    UpdateReferenceBrush();
    OnZoomChanged.ExecuteIfBound();
}

FSlateRenderTransform SViewport2DZoom::GetImageTransform(const FGeometry& Geometry) const
{
    FVector2f Offset(GetImageOffset(Geometry));
    if (bMirrored)
    {
        Offset.X += Geometry.GetLocalSize().X * Zoom;
        return FSlateRenderTransform(FScale2D(FVector2f(-Zoom, Zoom)), Offset);
    }
    return FSlateRenderTransform(Zoom, Offset);
}

namespace
{
    bool IsReferenceImagePath(const FString& Path)
    {
        const FString Extension = FPaths::GetExtension(Path).ToLower();
        return Extension == TEXT("png") || Extension == TEXT("jpg") || Extension == TEXT("jpeg")
            || Extension == TEXT("bmp") || Extension == TEXT("tga");
    }

    bool IsTextureAsset(const FAssetData& Asset)
    {
        return Asset.AssetClassPath == UTexture2D::StaticClass()->GetClassPathName();
    }
}

bool SViewport2DZoom::CanDropReference(const TSharedPtr<FDragDropOperation>& Operation) const
{
    if (!Operation)
    {
        return false;
    }
    if (Operation->IsOfType<FExternalDragOperation>())
    {
        const auto Files = StaticCastSharedPtr<FExternalDragOperation>(Operation);
        return Files->HasFiles() && Files->GetFiles().ContainsByPredicate(IsReferenceImagePath);
    }
    if (Operation->IsOfType<FAssetDragDropOp>())
    {
        return StaticCastSharedPtr<FAssetDragDropOp>(Operation)->GetAssets().ContainsByPredicate(IsTextureAsset);
    }
    return false;
}

EVisibility SViewport2DZoom::GetDropVisibility() const
{
    return FSlateApplication::IsInitialized()
        && CanDropReference(FSlateApplication::Get().GetDragDroppingContent())
        ? EVisibility::Visible : EVisibility::HitTestInvisible;
}

FReply SViewport2DZoom::OnDragOver(const FGeometry&, const FDragDropEvent& Event)
{
    return CanDropReference(Event.GetOperation()) ? FReply::Handled() : FReply::Unhandled();
}

FReply SViewport2DZoom::OnDrop(const FGeometry&, const FDragDropEvent& Event)
{
    const auto Operation = Event.GetOperation();
    if (!CanDropReference(Operation))
    {
        return FReply::Unhandled();
    }
    if (Operation->IsOfType<FExternalDragOperation>())
    {
        const auto Files = StaticCastSharedPtr<FExternalDragOperation>(Operation);
        LoadReferenceFile(*Files->GetFiles().FindByPredicate(IsReferenceImagePath));
    }
    else
    {
        const auto Assets = StaticCastSharedPtr<FAssetDragDropOp>(Operation);
        const FAssetData* Asset = Assets->GetAssets().FindByPredicate(IsTextureAsset);
        if (UTexture2D* Texture = Cast<UTexture2D>(Asset->GetAsset()))
        {
            SetReference(Texture);
            SetReferenceEnabled(true);
        }
        else
        {
            FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ReferenceAssetFailed", "无法加载参考纹理。"));
        }
    }
    return FReply::Handled();
}

void SViewport2DZoom::BrowseReference()
{
    IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
    TArray<FString> Files;
    if (Desktop && Desktop->OpenFileDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(AsShared()),
        LOCTEXT("OpenReference", "打开参考图").ToString(), FString(), FString(),
        TEXT("Image files (*.png;*.jpg;*.jpeg;*.bmp;*.tga)|*.png;*.jpg;*.jpeg;*.bmp;*.tga"),
        EFileDialogFlags::None, Files) && !Files.IsEmpty())
    {
        LoadReferenceFile(Files[0]);
    }
}

void SViewport2DZoom::LoadReferenceFile(const FString& Path)
{
    FImage Image;
    if (FImageUtils::LoadImage(*Path, Image))
    {
        // ImageWrapper treats 16-bit PNG samples as linear. External reference PNGs use sRGB.
        if ((Image.Format == ERawImageFormat::RGBA16 || Image.Format == ERawImageFormat::G16)
            && FPaths::GetExtension(Path).Equals(TEXT("png"), ESearchCase::IgnoreCase))
        {
            FImage LinearImage;
            Image.Linearize(static_cast<uint8>(UE::Color::EEncoding::sRGB), LinearImage);
            Image = MoveTemp(LinearImage);
        }

        if (UTexture2D* Texture = FImageUtils::CreateTexture2DFromImage(Image))
        {
            ReferenceTexture.Reset(Texture);
            GrayscaleReferenceTexture.Reset(MakeGrayscaleTexture(Image));
            UpdateReferenceBrush();
            SetReferenceEnabled(true);
            return;
        }
    }
    FMessageDialog::Open(EAppMsgType::Ok, FText::Format(
        LOCTEXT("ReferenceFileFailed", "无法打开参考图 {0}。"), FText::FromString(FPaths::GetCleanFilename(Path))));
}

void SViewport2DZoom::SetReference(UTexture2D* Texture)
{
    ReferenceTexture.Reset(Texture);
    GrayscaleReferenceTexture.Reset();
    UpdateReferenceBrush();
}

void SViewport2DZoom::UpdateReferenceBrush()
{
    if (bGrayscale && ReferenceTexture.IsValid() && !GrayscaleReferenceTexture.IsValid())
    {
        FImage Image;
        if (FImageUtils::GetTexture2DSourceImage(ReferenceTexture.Get(), Image))
        {
            GrayscaleReferenceTexture.Reset(MakeGrayscaleTexture(Image));
        }
    }
    ReferenceBrush.SetResourceObject(bGrayscale && GrayscaleReferenceTexture.IsValid()
        ? GrayscaleReferenceTexture.Get() : ReferenceTexture.Get());
}

void SViewport2DZoom::SetReferenceOpacity(float Opacity)
{
    ReferenceOpacity = FMath::Clamp(Opacity, 0.0f, 1.0f);
    Invalidate(EInvalidateWidgetReason::Paint);
}

bool SViewport2DZoom::AdjustReferenceOpacity(float WheelDelta)
{
    if (!bReferenceEnabled || !HasReference())
    {
        return false;
    }
    SetReferenceOpacity(ReferenceOpacity + WheelDelta * 0.05f);
    return true;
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
