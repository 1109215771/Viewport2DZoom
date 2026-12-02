#include "Viewport2DZoomInput.h"

#include "EditorGizmos/EditorTransformGizmoUtil.h"
#include "EditorGizmos/TransformGizmo.h"
#include "EditorModeManager.h"
#include "LevelEditorViewport.h"
#include "SViewport2DZoom.h"
#include "SceneView.h"
#include "SLevelViewport.h"
#include "Tools/EdModeInteractiveToolsContext.h"
#include "UnrealWidget.h"
#include "Widgets/SViewport.h"

#if !UE_VERSION_OLDER_THAN(5, 8, 0)
#include "EditorGizmos/EditorTRSGizmo.h"
#endif

FViewport2DZoomInput::FViewport2DZoomInput(const TSharedRef<SLevelViewport>& InLevelViewport,
    const TSharedRef<SViewport>& InWidget, const TSharedRef<ISlateViewport>& InNative,
    const TSharedRef<SViewport2DZoom>& InOverlay, FSimpleDelegate InToggleModeWidgets)
    : LevelViewport(InLevelViewport)
    , Widget(InWidget)
    , Native(InNative)
    , Overlay(InOverlay)
    , ToggleModeWidgets(MoveTemp(InToggleModeWidgets))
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
#if UE_VERSION_OLDER_THAN(5, 8, 0)
    // Older scene viewports convert local units to pixels with the layout scale.
    return Geometry.MakeChild(Size, FSlateLayoutTransform(),
        Overlay->GetImageTransform(Geometry), FVector2f::ZeroVector);
#else
    // 5.8 normalizes pixels by the absolute draw size. Match the virtual layout
    // scale to the image scale so the screen position is inverted only once.
    const FVector2f Offset(Overlay->GetImageOffset(Geometry));
    return Geometry.MakeChild(Size, FSlateLayoutTransform(Overlay->GetZoom(), Offset),
        FSlateRenderTransform(FScale2D(FVector2f(Overlay->IsMirrored() ? -1.0f : 1.0f, 1.0f))),
        FVector2f(0.5f, 0.5f));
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
    FVector2D ImagePosition = Position;
    if (Overlay->IsMirrored())
    {
        ImagePosition.X = Geometry.GetLocalSize().X * PixelsPerUnit.X - Position.X;
    }
    return ImagePosition * Overlay->GetZoom() + Overlay->GetImageOffset(Geometry) * PixelsPerUnit;
}

bool FViewport2DZoomInput::HitsTransformHandle(const FGeometry& Geometry, const FPointerEvent& Event) const
{
    const TSharedPtr<SLevelViewport> Level = LevelViewport.Pin();
    FViewport* const Viewport = Level ? Level->GetActiveViewport() : nullptr;
    if (!Viewport || !Overlay->AreModeWidgetsVisible())
    {
        return false;
    }

    FLevelEditorViewportClient& Client = Level->GetLevelViewportClient();
    if (Client.Viewport != Viewport || !Client.EngineShowFlags.ModeWidgets
        || Client.GetWidgetMode() == UE::Widget::WM_None)
    {
        return false;
    }

    const FGeometry NativeGeometry = InputGeometry(Geometry);
    const FIntPoint Size = Viewport->GetSizeXY();
    // Match FSceneViewport's mouse coordinates after pan, zoom and mirroring.
#if UE_VERSION_OLDER_THAN(5, 8, 0)
    const FVector2D PixelScale(Geometry.Scale, Geometry.Scale);
#else
    const FVector2D PixelScale = UE::Slate::Viewport::GetViewportLocalToPixelScale(NativeGeometry, FVector2D(Size));
#endif
    const FVector2D Pixel = NativeGeometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) * PixelScale;
    if (Pixel.X < 0.0 || Pixel.Y < 0.0 || Pixel.X >= Size.X || Pixel.Y >= Size.Y)
    {
        return false;
    }
    const FIntPoint Position = Pixel.IntPoint();

    const FEditorModeTools* ModeTools = Client.GetModeTools();
#if UE_VERSION_OLDER_THAN(5, 8, 0)
    const bool bUsesToolsGizmo = ModeTools != nullptr;
#else
    const bool bUsesToolsGizmo = ModeTools && ModeTools->UsesViewportITF();
#endif
    const UModeManagerInteractiveToolsContext* ToolsContext =
        bUsesToolsGizmo ? ModeTools->GetInteractiveToolsContext() : nullptr;
    UTransformGizmo* Gizmo = ToolsContext
        ? UE::EditorTransformGizmoUtil::FindDefaultTransformGizmo(ToolsContext->ToolManager)
        : nullptr;
    if (Gizmo)
    {
        FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(
            Viewport, Client.GetScene(), Client.EngineShowFlags).SetRealtimeUpdate(Client.IsRealtime()));
        const FSceneView* View = Client.CalcSceneView(&ViewFamily);
        if (!View)
        {
            return false;
        }

        const FViewportCursorLocation Cursor(View, &Client, Position.X, Position.Y);
        const FVector Direction = Cursor.GetDirection();
        const FVector Origin = Client.IsOrtho() ? Cursor.GetOrigin() - UE_FLOAT_HUGE_DISTANCE * Direction : Cursor.GetOrigin();
        const FInputDeviceRay Ray(FRay(Origin, Direction, true), FVector2D(Position));
#if !UE_VERSION_OLDER_THAN(5, 8, 0)
        if (UEditorTRSGizmo* TRSGizmo = Cast<UEditorTRSGizmo>(Gizmo))
        {
            return TRSGizmo->CanBeginSingleClickAndDragSequence(Ray).bHit;
        }
#endif
        if (Gizmo->CanBeginClickDragSequence(Ray).bHit)
        {
            return true;
        }
    }

    const HWidgetAxis* Axis = HitProxyCast<HWidgetAxis>(Viewport->GetHitProxy(Position.X, Position.Y));
    return Axis && !Axis->bDisabled && Axis->Axis != EAxisList::None;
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

    // Leave the whole gesture with UE when the Alt+left press starts on a handle.
    if (bAltDrag && Button == EKeys::LeftMouseButton && HitsTransformHandle(Geometry, Event))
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
    if (Event.IsControlDown())
    {
        Overlay->AdjustReferenceOpacity(Event.GetWheelDelta());
        return FReply::Handled();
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

    const FKey Key = Event.GetKey();
    if (ViewShortcutKeys.Contains(Key))
    {
        return FReply::Handled();
    }

    if (!Event.IsRepeat() && Event.IsShiftDown() && !Event.IsAltDown() && !Event.IsControlDown()
        && !Event.IsCommandDown()
        && (Key == EKeys::S || Key == EKeys::D || Key == EKeys::G || (Key == EKeys::F && !bResetKeyDown)))
    {
        ViewShortcutKeys.Add(Key);
        if (Key == EKeys::F)
        {
            Overlay->ToggleMirror();
        }
        else if (Key == EKeys::D)
        {
            ToggleModeWidgets.ExecuteIfBound();
        }
        else if (Key == EKeys::G)
        {
            Overlay->SetGrayscale(!Overlay->IsGrayscale());
        }
        else
        {
            Overlay->SetReferenceEnabled(!Overlay->IsReferenceEnabled());
        }
        return FReply::Handled();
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

    if (ViewShortcutKeys.Remove(Event.GetKey()) > 0)
    {
        return FReply::Handled();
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
    ViewShortcutKeys.Reset();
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
