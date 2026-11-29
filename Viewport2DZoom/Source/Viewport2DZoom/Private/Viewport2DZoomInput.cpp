#include "Viewport2DZoomInput.h"

#include "SViewport2DZoom.h"
#include "Widgets/SViewport.h"

FViewport2DZoomInput::FViewport2DZoomInput(const TSharedRef<SViewport>& InWidget, const TSharedRef<ISlateViewport>& InNative,
    const TSharedRef<SViewport2DZoom>& InOverlay)
    : Widget(InWidget)
    , Native(InNative)
    , Overlay(InOverlay)
{
}

void FViewport2DZoomInput::Restore()
{
    if (const TSharedPtr<SViewport> Source = Widget.Pin(); Source && Source->GetViewportInterface().Pin().Get() == this)
    {
        if (const TSharedPtr<ISlateViewport> Pinned = Native.Pin())
        {
            Source->SetViewportInterface(Pinned.ToSharedRef());
        }
    }
}

bool FViewport2DZoomInput::IsAttached() const
{
    const TSharedPtr<SViewport> Source = Widget.Pin();
    return Native.IsValid() && Source && Source->GetViewportInterface().Pin().Get() == this;
}

FGeometry FViewport2DZoomInput::InputGeometry(const FGeometry& Geometry) const
{
    const FVector2f Size(Geometry.GetLocalSize());
    const FVector2f Offset(Overlay->GetImageOffset(Geometry));
#if UE_VERSION_OLDER_THAN(5, 8, 0)
    // Older scene viewports convert local units to pixels with the layout scale.
    return Geometry.MakeChild(Size, FSlateLayoutTransform(),
        FSlateRenderTransform(Overlay->GetZoom(), Offset), FVector2f::ZeroVector);
#else
    // 5.8 normalizes pixels by the absolute draw size. Match the virtual layout
    // scale to the image scale so the screen position is inverted only once.
    return Geometry.MakeChild(Size, FSlateLayoutTransform(Overlay->GetZoom(), Offset));
#endif
}

void FViewport2DZoomInput::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return;
    }

    Pinned->Tick(InputGeometry(Geometry), CurrentTime, DeltaTime);
}

FCursorReply FViewport2DZoomInput::OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FCursorReply::Unhandled();
    }

    return Pinned->OnCursorQuery(InputGeometry(Geometry), Event);
}

FVector2D FViewport2DZoomInput::GetSoftwareCursorPosition() const
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FVector2D::ZeroVector;
    }

    const TSharedPtr<SViewport> Source = Widget.Pin();
    const FVector2D Position = Pinned->GetSoftwareCursorPosition();
    if (!Source)
    {
        return Position;
    }

    const FGeometry& Geometry = Source->GetCachedGeometry();
#if UE_VERSION_OLDER_THAN(5, 8, 0)
    const FVector2D PixelsPerUnit(Geometry.Scale, Geometry.Scale);
#else
    const FVector2D PixelsPerUnit = UE::Slate::Viewport::GetViewportLocalToPixelScale(Geometry, FVector2D(Pinned->GetSize()));
#endif
    return Position * Overlay->GetZoom() + Overlay->GetImageOffset(Geometry) * PixelsPerUnit;
}

FReply FViewport2DZoomInput::BeginDrag(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const TSharedPtr<SViewport> Source = Widget.Pin();
    if (!Source || Event.IsTouchEvent())
    {
        return FReply::Unhandled();
    }
    FReply Reply = FReply::Handled();
    const FKey Button = Event.GetEffectingButton();
    const FKey GestureButton = DragButton.IsValid() && Source->HasMouseCapture() ? DragButton : Button;
    if (!bFreezeWhileDragging || (GestureButton != EKeys::RightMouseButton
        && bLockPanAtOriginalFraming && Overlay->IsAtOriginalFraming()))
    {
        // Match native viewport input so Slate keeps ticking the scene during a drag.
        Reply.PreventThrottling();
    }
    if (DragButton.IsValid() && Source->HasMouseCapture())
    {
        return Reply;
    }

    DragButton = FKey();
    const bool bAltDrag = Event.IsAltDown()
        && (Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton);
    if (Source->HasMouseCapture() || (Button != EKeys::MiddleMouseButton && !bAltDrag))
    {
        return FReply::Unhandled();
    }

    DragButton = Button;
    DragAnchor = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    return Reply.SetUserFocus(Source.ToSharedRef()).CaptureMouse(Source.ToSharedRef());
}

bool FViewport2DZoomInput::ShouldBlockSelection(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Event.IsTouchEvent() || Event.GetEffectingButton() != EKeys::LeftMouseButton)
    {
        return false;
    }

    const FVector2D Point = InputGeometry(Geometry).AbsoluteToLocal(Event.GetScreenSpacePosition());
    const FVector2D Size = Geometry.GetLocalSize();
    bBlockedSelectionPress = Point.X < 0.0 || Point.Y < 0.0 || Point.X >= Size.X || Point.Y >= Size.Y;
    return bBlockedSelectionPress;
}

FReply FViewport2DZoomInput::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FReply::Unhandled();
    }

    const FReply DragReply = BeginDrag(Geometry, Event);
    if (DragReply.IsEventHandled())
    {
        return DragReply;
    }
    return ShouldBlockSelection(Geometry, Event) ? FReply::Handled().PreventThrottling()
        : Pinned->OnMouseButtonDown(InputGeometry(Geometry), Event);
}

FReply FViewport2DZoomInput::OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FReply::Unhandled();
    }

    const FReply DragReply = BeginDrag(Geometry, Event);
    if (DragReply.IsEventHandled())
    {
        return DragReply;
    }
    return ShouldBlockSelection(Geometry, Event) ? FReply::Handled().PreventThrottling()
        : Pinned->OnMouseButtonDoubleClick(InputGeometry(Geometry), Event);
}

FReply FViewport2DZoomInput::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FReply::Unhandled();
    }

    if (bBlockedSelectionPress && !Event.IsTouchEvent() && Event.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        bBlockedSelectionPress = false;
        if (DragButton != EKeys::LeftMouseButton)
        {
            return FReply::Handled();
        }
    }
    if (DragButton.IsValid() && !Event.IsTouchEvent())
    {
        if (Event.GetEffectingButton() == DragButton)
        {
            DragButton = FKey();
            return FReply::Handled().ReleaseMouseCapture();
        }
        return FReply::Handled();
    }
    return Pinned->OnMouseButtonUp(InputGeometry(Geometry), Event);
}

FReply FViewport2DZoomInput::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FReply::Unhandled();
    }

    const TSharedPtr<SViewport> Source = Widget.Pin();
    if (!DragButton.IsValid() || !Source || !Source->HasMouseCapture() || !Event.IsMouseButtonDown(DragButton))
    {
        DragButton = FKey();
        return Pinned->OnMouseMove(InputGeometry(Geometry), Event);
    }

    const FVector2D Current = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    const FVector2D Previous = Geometry.AbsoluteToLocal(Event.GetLastScreenSpacePosition());
    const FVector2D Delta = Current - Previous;
    if (DragButton == EKeys::RightMouseButton)
    {
        Overlay->ZoomAt(Geometry, DragAnchor, static_cast<float>(Delta.X / 32.0));
    }
    else if (!bLockPanAtOriginalFraming || !Overlay->IsAtOriginalFraming())
    {
        Overlay->PanBy(Delta);
    }
    return FReply::Handled();
}

FReply FViewport2DZoomInput::OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FReply::Unhandled();
    }

    if (Event.GetWheelDelta() == 0.0f)
    {
        return Pinned->OnMouseWheel(InputGeometry(Geometry), Event);
    }
    if (Event.IsMouseButtonDown(EKeys::RightMouseButton))
    {
        // A reserved 2D drag never sent its right-button press to the native viewport.
        if (DragButton == EKeys::RightMouseButton)
        {
            return FReply::Handled();
        }
        return Pinned->OnMouseWheel(InputGeometry(Geometry), Event);
    }
    Overlay->ZoomAt(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Event.GetWheelDelta());
    return FReply::Handled();
}

FReply FViewport2DZoomInput::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FReply::Unhandled();
    }

    if (Event.GetKey() == EKeys::F && (bResetKeyDown ||
        (!Event.IsAltDown() && !Event.IsControlDown() && !Event.IsShiftDown() && !Event.IsCommandDown())))
    {
        bResetKeyDown = true;
        Overlay->ResetView();
        return FReply::Handled();
    }
    return Pinned->OnKeyDown(InputGeometry(Geometry), Event);
}

FReply FViewport2DZoomInput::OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return FReply::Unhandled();
    }

    if (Event.GetKey() == EKeys::F && bResetKeyDown)
    {
        bResetKeyDown = false;
        return FReply::Handled();
    }
    return Pinned->OnKeyUp(InputGeometry(Geometry), Event);
}

void FViewport2DZoomInput::OnFocusLost(const FFocusEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return;
    }

    bResetKeyDown = false;
    Pinned->OnFocusLost(Event);
}

void FViewport2DZoomInput::OnViewportDeactivated(const FWindowActivateEvent& Event)
{
    const TSharedPtr<ISlateViewport> Pinned = Native.Pin();
    if (!Pinned)
    {
        return;
    }

    DragButton = FKey();
    bResetKeyDown = false;
    Pinned->OnViewportDeactivated(Event);
}
