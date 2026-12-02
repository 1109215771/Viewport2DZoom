#pragma once

#include "Delegates/Delegate.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "Layout/Geometry.h"
#include "Misc/EngineVersionComparison.h"
#include "Rendering/RenderingCommon.h"

class SLevelViewport;
class SViewport;
class SViewport2DZoom;

// Keep Slate's existing viewport widget, focus and capture. Only the geometry
// given to the scene viewport for input follows the magnified image.
class FViewport2DZoomInput final : public ISlateViewport
{
public:
    FViewport2DZoomInput(const TSharedRef<SLevelViewport>& InLevelViewport,
        const TSharedRef<SViewport>& InWidget, const TSharedRef<ISlateViewport>& InNative,
        const TSharedRef<SViewport2DZoom>& InOverlay, FSimpleDelegate InToggleModeWidgets);

    void Restore();
    bool IsAttached() const;
    void SetFreezeWhileDragging(bool bFreeze) { bFreezeWhileDragging = bFreeze; }
    void SetLockPanAtOriginalFraming(bool bLock) { bLockPanAtOriginalFraming = bLock; }
    TSharedRef<SViewport2DZoom> GetOverlay() const { return Overlay; }

    virtual FIntPoint GetSize() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->GetSize() : FIntPoint::ZeroValue;
    }
    virtual FSlateShaderResource* GetViewportRenderTargetTexture() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->GetViewportRenderTargetTexture() : nullptr;
    }
    virtual EPixelFormat GetSceneTargetFormat() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->GetSceneTargetFormat() : ISlateViewport::GetSceneTargetFormat();
    }
    virtual bool IsViewportTextureAlphaOnly() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->IsViewportTextureAlphaOnly() : ISlateViewport::IsViewportTextureAlphaOnly();
    }
    virtual bool IsStereoscopic3D() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->IsStereoscopic3D() : ISlateViewport::IsStereoscopic3D();
    }
    virtual bool UseSeparateRenderTarget() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->UseSeparateRenderTarget() : ISlateViewport::UseSeparateRenderTarget();
    }
    virtual ESlateViewportDynamicRange GetViewportDynamicRange() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->GetViewportDynamicRange() : ISlateViewport::GetViewportDynamicRange();
    }
    virtual bool RequiresVsync() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->RequiresVsync() : false;
    }
    virtual bool AllowScaling() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->AllowScaling() : ISlateViewport::AllowScaling();
    }

#if UE_VERSION_OLDER_THAN(5, 8, 0)
    virtual void OnDrawViewport(const FGeometry& Geometry, const FSlateRect& CullRect, FSlateWindowElementList& Elements,
        int32 Layer, const FWidgetStyle& Style, bool bEnabled) override
    {
        if (const TSharedPtr<ISlateViewport> Pinned = Native.Pin())
        {
            Pinned->OnDrawViewport(Geometry, CullRect, Elements, Layer, Style, bEnabled);
        }
    }
#else
    virtual bool IsCameraCut() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->IsCameraCut() : false;
    }
    virtual TUniquePtr<UE::Slate::FPaintScope> Paint(const FGeometry& Geometry, const FSlateRect& CullRect,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->Paint(Geometry, CullRect, Elements, Layer, Style, bEnabled) : nullptr;
    }
#endif

    virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
    virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual TOptional<TSharedRef<SWidget>> OnMapCursor(const FCursorReply& Reply) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnMapCursor(Reply) : ISlateViewport::OnMapCursor(Reply);
    }
    virtual bool IsSoftwareCursorVisible() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->IsSoftwareCursorVisible() : ISlateViewport::IsSoftwareCursorVisible();
    }
    virtual FVector2D GetSoftwareCursorPosition() const override;

    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (const TSharedPtr<ISlateViewport> Pinned = Native.Pin())
        {
            Pinned->OnMouseEnter(InputGeometry(Geometry), Event);
        }
    }
    virtual void OnMouseLeave(const FPointerEvent& Event) override
    {
        if (const TSharedPtr<ISlateViewport> Pinned = Native.Pin())
        {
            Pinned->OnMouseLeave(Event);
        }
    }
    virtual void OnFinishedPointerInput() override
    {
        if (const TSharedPtr<ISlateViewport> Pinned = Native.Pin())
        {
            Pinned->OnFinishedPointerInput();
        }
    }

    virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual FReply OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual FReply OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnKeyChar(InputGeometry(Geometry), Event) : ISlateViewport::OnKeyChar(InputGeometry(Geometry), Event);
    }
    virtual FReply OnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnAnalogValueChanged(InputGeometry(Geometry), Event) : ISlateViewport::OnAnalogValueChanged(InputGeometry(Geometry), Event);
    }
    virtual FReply OnFocusReceived(const FFocusEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnFocusReceived(Event) : ISlateViewport::OnFocusReceived(Event);
    }
    virtual void OnFocusLost(const FFocusEvent& Event) override;
    virtual TOptional<bool> OnQueryShowFocus(EFocusCause Cause) const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnQueryShowFocus(Cause) : ISlateViewport::OnQueryShowFocus(Cause);
    }
    virtual FPopupMethodReply OnQueryPopupMethod() const override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnQueryPopupMethod() : ISlateViewport::OnQueryPopupMethod();
    }
    virtual FNavigationReply OnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnNavigation(InputGeometry(Geometry), Event) : ISlateViewport::OnNavigation(InputGeometry(Geometry), Event);
    }
    virtual bool HandleNavigation(uint32 UserIndex, TSharedPtr<SWidget> Destination) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->HandleNavigation(UserIndex, Destination) : ISlateViewport::HandleNavigation(UserIndex, Destination);
    }

    virtual FReply OnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnTouchStarted(InputGeometry(Geometry), Event) : ISlateViewport::OnTouchStarted(InputGeometry(Geometry), Event);
    }
    virtual FReply OnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnTouchMoved(InputGeometry(Geometry), Event) : ISlateViewport::OnTouchMoved(InputGeometry(Geometry), Event);
    }
    virtual FReply OnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnTouchEnded(InputGeometry(Geometry), Event) : ISlateViewport::OnTouchEnded(InputGeometry(Geometry), Event);
    }
    virtual FReply OnTouchForceChanged(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnTouchForceChanged(InputGeometry(Geometry), Event) : ISlateViewport::OnTouchForceChanged(InputGeometry(Geometry), Event);
    }
    virtual FReply OnTouchFirstMove(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnTouchFirstMove(InputGeometry(Geometry), Event) : ISlateViewport::OnTouchFirstMove(InputGeometry(Geometry), Event);
    }
    virtual FReply OnTouchGesture(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnTouchGesture(InputGeometry(Geometry), Event) : ISlateViewport::OnTouchGesture(InputGeometry(Geometry), Event);
    }
    virtual FReply OnMotionDetected(const FGeometry& Geometry, const FMotionEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnMotionDetected(InputGeometry(Geometry), Event) : ISlateViewport::OnMotionDetected(InputGeometry(Geometry), Event);
    }

    virtual FReply OnRequestWindowClose() override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnRequestWindowClose() : ISlateViewport::OnRequestWindowClose();
    }
    virtual void OnViewportClosed() override
    {
        if (const TSharedPtr<ISlateViewport> Pinned = Native.Pin())
        {
            Pinned->OnViewportClosed();
        }
    }
    virtual TWeakPtr<SWidget> GetWidget() override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->GetWidget() : ISlateViewport::GetWidget();
    }
    virtual FReply OnViewportActivated(const FWindowActivateEvent& Event) override
    {
        const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
        return Pinned ? Pinned->OnViewportActivated(Event) : ISlateViewport::OnViewportActivated(Event);
    }
    virtual void OnViewportDeactivated(const FWindowActivateEvent& Event) override;

private:
    FGeometry InputGeometry(const FGeometry& Geometry) const;
    bool HitsTransformHandle(const FGeometry& Geometry, const FPointerEvent& Event) const;
    bool ShouldBlockSelection(const FGeometry& Geometry, const FPointerEvent& Event);
    FReply BeginDrag(const FGeometry& Geometry, const FPointerEvent& Event);

    TWeakPtr<SLevelViewport> LevelViewport;
    TWeakPtr<SViewport> Widget;
    // SEditorViewport requires sole ownership of its scene viewport at destruction.
    TWeakPtr<ISlateViewport> Native;
    TSharedRef<SViewport2DZoom> Overlay;
    FSimpleDelegate ToggleModeWidgets;
    FKey DragButton;
    FVector2D DragAnchor = FVector2D::ZeroVector;
    TSet<FKey> ViewShortcutKeys;
    bool bResetKeyDown = false;
    bool bFreezeWhileDragging = false;
    bool bLockPanAtOriginalFraming = true;
    bool bBlockedSelectionPress = false;
};
