#pragma once

#include "Templates/Atomic.h"
#include "SceneViewExtension.h"

class SLevelViewport;
class SViewport2DZoom;

// Override render resolution for this editor view family without changing the
// viewport client's screen-percentage preview setting.
class FViewport2DZoomResolution final : public FSceneViewExtensionBase
{
public:
    static constexpr int32 MinimumPercentage = 100;
    static constexpr int32 DefaultMaximumPercentage = 150;
    static constexpr int32 MaximumPercentage = 200;

    FViewport2DZoomResolution(const FAutoRegister& AutoRegister, const TSharedRef<SLevelViewport>& InViewport,
        const TSharedRef<SViewport2DZoom>& InOverlay, int32 InMaximumPercentage);

    void SetMaximumPercentage(int32 Value) { Maximum = Value; }
    void SetAdjustmentEnabled(bool bAdjust);
    void SetSelectionHighlightEnabled(bool bShow) { bSelectionHighlightEnabled = bShow; }
    bool IsSelectionHighlightEnabled() const { return bSelectionHighlightEnabled; }
    void Disable() { bEnabled = false; }
    TOptional<double> GetLastRenderPercentage() const;
    static int32 GetNativePercentage(const SLevelViewport& Viewport);

    virtual void SetupView(FSceneViewFamily& ViewFamily, FSceneView& View) override;
    virtual void PreRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& ViewFamily) override;
    virtual int32 GetPriority() const override { return TNumericLimits<int32>::Min(); }

protected:
    virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;

private:
    TWeakPtr<SLevelViewport> Viewport;
    TWeakPtr<SViewport2DZoom> Overlay;
    int32 Maximum;
    TAtomic<int32> LastRenderedPercentageTenths{-1};
    TAtomic<bool> bAdjustmentEnabled{false};
    bool bSelectionHighlightEnabled = true;
    bool bEnabled = true;
};
