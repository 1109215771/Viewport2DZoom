#include "Viewport2DZoomResolution.h"

#include "EngineModule.h"
#include "LegacyScreenPercentageDriver.h"
#include "LevelEditorViewport.h"
#include "RenderGraphBuilder.h"
#include "RendererInterface.h"
#include "SLevelViewport.h"
#include "SViewport2DZoom.h"
#include "SceneView.h"
#include "UnrealClient.h"

FViewport2DZoomResolution::FViewport2DZoomResolution(const FAutoRegister& AutoRegister,
    const TSharedRef<SLevelViewport>& InViewport, const TSharedRef<SViewport2DZoom>& InOverlay, int32 InMaximumPercentage)
    : FSceneViewExtensionBase(AutoRegister)
    , Viewport(InViewport)
    , Overlay(InOverlay)
    , Maximum(InMaximumPercentage)
{
}

int32 FViewport2DZoomResolution::GetNativePercentage(const SLevelViewport& Viewport)
{
    const FLevelEditorViewportClient& Client = Viewport.GetLevelViewportClient();
    if (!Client.Viewport || !Client.SupportsPreviewResolutionFraction())
    {
        return 100;
    }
    return Client.IsPreviewingScreenPercentage()
        ? Client.GetPreviewScreenPercentage()
        : FMath::RoundToInt(Client.GetDefaultPrimaryResolutionFractionTarget() * 100.0f);
}

bool FViewport2DZoomResolution::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const
{
    const TSharedPtr<SLevelViewport> LevelViewport = Viewport.Pin();
    return bEnabled && bAdjustmentEnabled && Context.Viewport && LevelViewport && Overlay.IsValid()
        && Context.Viewport == LevelViewport->GetActiveViewport();
}

void FViewport2DZoomResolution::SetAdjustmentEnabled(bool bAdjust)
{
    bAdjustmentEnabled = bAdjust;
    LastRenderedPercentageTenths.Store(-1);
}

TOptional<double> FViewport2DZoomResolution::GetLastRenderPercentage() const
{
    const int32 Tenths = LastRenderedPercentageTenths.Load();
    return Tenths >= 0 ? TOptional<double>(Tenths / 10.0) : TOptional<double>();
}

void FViewport2DZoomResolution::PreRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& ViewFamily)
{
    if (ViewFamily.EngineShowFlags.HitProxies || ViewFamily.Views.IsEmpty())
    {
        return;
    }

    const FSceneView* View = ViewFamily.Views[0];
    const int32 OutputWidth = View->UnscaledViewRect.Width();
    if (OutputWidth <= 0)
    {
        return;
    }

    // Measure the rectangle UE actually rendered before upscaling.
    int32* RenderedTenths = GraphBuilder.AllocPOD<int32>();
    *RenderedTenths = -1;
    IRendererModule& Renderer = GetRendererModule();
    const FDelegateHandle Handle = Renderer.RegisterPostOpaqueRenderDelegate(
        FPostOpaqueRenderDelegate::CreateLambda([View, OutputWidth, RenderedTenths](FPostOpaqueRenderParameters& Parameters)
        {
            if (Parameters.Uid == View && Parameters.ViewportRect.Width() > 0)
            {
                *RenderedTenths = FMath::RoundToInt(1000.0 * Parameters.ViewportRect.Width() / OutputWidth);
            }
        }));
    const auto Extension = StaticCastSharedRef<FViewport2DZoomResolution>(AsShared());
    GraphBuilder.AddPostExecuteCallback([Extension, &Renderer, Handle, RenderedTenths]
    {
        Renderer.RemovePostOpaqueRenderDelegate(Handle);
        Extension->LastRenderedPercentageTenths.Store(*RenderedTenths);
    });
}

void FViewport2DZoomResolution::SetupView(FSceneViewFamily& ViewFamily, FSceneView& View)
{
    const TSharedPtr<SLevelViewport> LevelViewport = Viewport.Pin();
    const TSharedPtr<SViewport2DZoom> ZoomOverlay = Overlay.Pin();
    if (!bEnabled || !bAdjustmentEnabled || !LevelViewport || !ZoomOverlay || ViewFamily.RenderTarget != LevelViewport->GetActiveViewport())
    {
        return;
    }

    // The editor verifies its driver has not been set before constructing a view.
    // SetupView runs after that check and can also distinguish the picking pass.
    if (ViewFamily.EngineShowFlags.HitProxies)
    {
        return;
    }

    if (ViewFamily.GetScreenPercentageInterface())
    {
        return;
    }

    const FLevelEditorViewportClient& Client = LevelViewport->GetLevelViewportClient();
    if (!Client.SupportsPreviewResolutionFraction() || !ViewFamily.SupportsScreenPercentage()
        || ViewFamily.EngineShowFlags.StereoRendering)
    {
        return;
    }

    const int32 Baseline = GetNativePercentage(*LevelViewport);
    const int32 Scaled = FMath::RoundToInt(Baseline * FMath::Max(1.0f, ZoomOverlay->GetZoom()));
    const int32 Requested = FMath::Max(Baseline, FMath::Min(Scaled, Maximum));
    if (Requested > Baseline)
    {
        ViewFamily.EngineShowFlags.SetScreenPercentage(Requested != 100);
        ViewFamily.SetScreenPercentageInterface(new FLegacyScreenPercentageDriver(ViewFamily, Requested / 100.0f));
    }
}
