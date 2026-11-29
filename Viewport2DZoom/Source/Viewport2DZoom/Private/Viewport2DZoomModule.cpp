#include "Containers/Ticker.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "LevelEditorViewport.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "SLevelViewport.h"
#include "SViewport2DZoom.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Viewport2DZoomInput.h"
#include "Viewport2DZoomResolution.h"
#include "ViewportToolbar/UnrealEdViewportToolbarContext.h"
#include "Widgets/SViewport.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "Viewport2DZoom"

namespace
{
    class SCinematicMarginInput final : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SCinematicMarginInput) {}
        SLATE_END_ARGS()

        void Construct(const FArguments&, TWeakPtr<SViewport> InSource, TWeakPtr<FViewport2DZoomInput> InInput)
        {
            Source = InSource;
            Input = InInput;
        }

        virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
        virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
            int32 LayerId, const FWidgetStyle&, bool) const override { return LayerId; }

        virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override
        {
            return RoutePointer(Event, &FViewport2DZoomInput::OnMouseButtonDown);
        }

        virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override
        {
            return RoutePointer(Event, &FViewport2DZoomInput::OnMouseButtonUp);
        }

        virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent& Event) override
        {
            return RoutePointer(Event, &FViewport2DZoomInput::OnMouseButtonDoubleClick);
        }

        virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& Event) override
        {
            return RoutePointer(Event, &FViewport2DZoomInput::OnMouseMove);
        }

        virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override
        {
            return RoutePointer(Event, &FViewport2DZoomInput::OnMouseWheel);
        }

        virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override
        {
            SLeafWidget::OnMouseEnter(Geometry, Event);
            const TSharedPtr<SViewport> Viewport = Source.Pin();
            const TSharedPtr<FViewport2DZoomInput> Handler = Input.Pin();
            if (Viewport && Handler && Handler->IsAttached())
            {
                Handler->OnMouseEnter(Viewport->GetTickSpaceGeometry(), Event);
            }
        }

        virtual void OnMouseLeave(const FPointerEvent& Event) override
        {
            SLeafWidget::OnMouseLeave(Event);
            if (const TSharedPtr<FViewport2DZoomInput> Handler = Input.Pin(); Handler && Handler->IsAttached())
            {
                Handler->OnMouseLeave(Event);
            }
        }

        virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent& Event) const override
        {
            const TSharedPtr<SViewport> Viewport = Source.Pin();
            const TSharedPtr<FViewport2DZoomInput> Handler = Input.Pin();
            return Viewport && Handler && Handler->IsAttached()
                ? Handler->OnCursorQuery(Viewport->GetTickSpaceGeometry(), Event) : FCursorReply::Unhandled();
        }

        virtual TOptional<TSharedRef<SWidget>> OnMapCursor(const FCursorReply& Reply) const override
        {
            const TSharedPtr<FViewport2DZoomInput> Handler = Input.Pin();
            return Handler && Handler->IsAttached() ? Handler->OnMapCursor(Reply) : TOptional<TSharedRef<SWidget>>();
        }

    private:
        using FPointerHandler = FReply (FViewport2DZoomInput::*)(const FGeometry&, const FPointerEvent&);

        FReply RoutePointer(const FPointerEvent& Event, FPointerHandler PointerHandler) const
        {
            const TSharedPtr<SViewport> Viewport = Source.Pin();
            const TSharedPtr<FViewport2DZoomInput> Handler = Input.Pin();
            // Use the original frame coordinates so the input proxy can invert the image transform.
            return Viewport && Handler && Handler->IsAttached()
                ? ((*Handler).*PointerHandler)(Viewport->GetTickSpaceGeometry(), Event) : FReply::Unhandled();
        }

        TWeakPtr<SViewport> Source;
        TWeakPtr<FViewport2DZoomInput> Input;
    };

    enum class ECinematicMargin { Left, Right, Top, Bottom };

    TSharedRef<SConstraintCanvas> MakeCinematicMarginInput(const TSharedPtr<SOverlay>& Host,
        const TSharedPtr<SWidget>& Canvas, const TSharedPtr<SViewport>& Source,
        const TSharedPtr<FViewport2DZoomInput>& Input)
    {
        // The fitted scene and its shot information are adjacent children of
        // Sequencer's central vertical box. Reserve the shot information for UE.
        TWeakPtr<SWidget> ShotInfo;
        FChildren* CanvasChildren = Canvas->GetChildren();
        if (CanvasChildren && CanvasChildren->Num() == 1)
        {
            const TSharedRef<SWidget> Content = CanvasChildren->GetChildAt(0);
            FChildren* ContentChildren = Content->GetChildren();
            if (Content->GetType() == FName(TEXT("SVerticalBox")) && ContentChildren && ContentChildren->Num() == 4)
            {
                ShotInfo = ContentChildren->GetChildAt(2);
            }
        }

        const TSharedRef<SConstraintCanvas> Margins = SNew(SConstraintCanvas);
        for (const ECinematicMargin Edge : {ECinematicMargin::Left, ECinematicMargin::Right,
            ECinematicMargin::Top, ECinematicMargin::Bottom})
        {
            Margins->AddSlot()
                .Alignment(FVector2D::ZeroVector)
                .Offset(TAttribute<FMargin>::CreateLambda([
                    HostWeak = TWeakPtr<SOverlay>(Host), CanvasWeak = TWeakPtr<SWidget>(Canvas),
                    SourceWeak = TWeakPtr<SViewport>(Source), ShotInfo, Edge]
                {
                    const TSharedPtr<SOverlay> Outer = HostWeak.Pin();
                    const TSharedPtr<SWidget> Display = CanvasWeak.Pin();
                    const TSharedPtr<SViewport> Viewport = SourceWeak.Pin();
                    if (!Outer || !Display || !Viewport)
                    {
                        return FMargin(0.0f);
                    }
                    const FGeometry& HostGeometry = Outer->GetPaintSpaceGeometry();
                    const auto InHost = [&HostGeometry](const FGeometry& Geometry, FVector2D Point)
                    {
                        return FVector2D(HostGeometry.AbsoluteToLocal(Geometry.LocalToAbsolute(Point)));
                    };
                    const FGeometry& DisplayGeometry = Display->GetPaintSpaceGeometry();
                    const FGeometry& Frame = Viewport->GetPaintSpaceGeometry();
                    const FVector2D Min = InHost(DisplayGeometry, FVector2D::ZeroVector);
                    const FVector2D Max = InHost(DisplayGeometry, DisplayGeometry.GetLocalSize());
                    const FVector2D FrameMin = InHost(Frame, FVector2D::ZeroVector);
                    const FVector2D FrameMax = InHost(Frame, Frame.GetLocalSize());
                    if (Max.X <= Min.X || Max.Y <= Min.Y || FrameMax.X <= FrameMin.X || FrameMax.Y <= FrameMin.Y)
                    {
                        return FMargin(0.0f);
                    }
                    FVector2D Start = Min;
                    FVector2D End = Max;
                    switch (Edge)
                    {
                    case ECinematicMargin::Left:
                        End.X = FMath::Clamp(FrameMin.X, Min.X, Max.X);
                        break;
                    case ECinematicMargin::Right:
                        Start.X = FMath::Clamp(FrameMax.X, Min.X, Max.X);
                        break;
                    case ECinematicMargin::Top:
                        Start.X = FMath::Clamp(FrameMin.X, Min.X, Max.X);
                        End.X = FMath::Clamp(FrameMax.X, Min.X, Max.X);
                        End.Y = FMath::Clamp(FrameMin.Y, Min.Y, Max.Y);
                        break;
                    case ECinematicMargin::Bottom:
                        Start.X = FMath::Clamp(FrameMin.X, Min.X, Max.X);
                        End.X = FMath::Clamp(FrameMax.X, Min.X, Max.X);
                        Start.Y = FrameMax.Y;
                        if (const TSharedPtr<SWidget> Info = ShotInfo.Pin(); Info && Info->GetVisibility() != EVisibility::Collapsed)
                        {
                            const FGeometry& InfoGeometry = Info->GetPaintSpaceGeometry();
                            Start.Y = FMath::Max(Start.Y, InHost(InfoGeometry, InfoGeometry.GetLocalSize()).Y);
                        }
                        Start.Y = FMath::Clamp(Start.Y, Min.Y, Max.Y);
                        break;
                    }
                    return FMargin(Start.X, Start.Y, End.X - Start.X, End.Y - Start.Y);
                }))
                [
                    SNew(SCinematicMarginInput, TWeakPtr<SViewport>(Source), TWeakPtr<FViewport2DZoomInput>(Input))
                ];
        }
        return Margins;
    }

    const FName ViewportToolbarName(TEXT("LevelEditor.ViewportToolbar"));
    const TCHAR* const SettingsSection = TEXT("Viewport2DZoom");
    const TCHAR* const FreezeWhileDraggingKey = TEXT("FreezeWhileDragging");
    const TCHAR* const LockPanAtOriginalFramingKey = TEXT("LockPanAtOriginalFraming");
    const TCHAR* const AdjustRenderPercentageKey = TEXT("AdjustRenderPercentage");

    FText MenuText(const FText& English, const FText& Chinese)
    {
        return FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("zh")
            ? Chinese : English;
    }

    FText FormatPercentage(double Percentage)
    {
        const FNumberFormattingOptions Options = FNumberFormattingOptions().SetMaximumFractionalDigits(1);
        return FText::Format(LOCTEXT("RenderPercentageFormat", "{0}%"), FText::AsNumber(Percentage, &Options));
    }
}

class FViewport2DZoomModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        if (GConfig)
        {
            GConfig->GetBool(SettingsSection, FreezeWhileDraggingKey, bFreezeWhileDragging, GEditorPerProjectIni);
            GConfig->GetBool(SettingsSection, LockPanAtOriginalFramingKey, bLockPanAtOriginalFraming, GEditorPerProjectIni);
            GConfig->GetBool(SettingsSection, AdjustRenderPercentageKey, bAdjustRenderPercentage, GEditorPerProjectIni);
        }
        UToolMenus::RegisterStartupCallback(
            FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FViewport2DZoomModule::RegisterToolbar));
        CleanupHandle = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateRaw(this, &FViewport2DZoomModule::PruneOverlays));
        PreBeginPIEHandle = FEditorDelegates::PreBeginPIE.AddLambda(
            [this](bool bIsSimulating) { CloseAllOverlays(); });
    }

    virtual void ShutdownModule() override
    {
        CloseAllOverlays();
        FTSTicker::RemoveTicker(CleanupHandle);
        FlushRenderingCommands();
        FEditorDelegates::PreBeginPIE.Remove(PreBeginPIEHandle);
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
    }

private:
    struct FActiveViewport
    {
        TSharedPtr<FViewport2DZoomInput> Input;
        TSharedPtr<FViewport2DZoomResolution, ESPMode::ThreadSafe> Resolution;
        TWeakPtr<SOverlay> CinematicHost;
        TSharedPtr<SWidget> CinematicInputMargins;
    };

    void RegisterToolbar()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenus* ToolMenus = UToolMenus::Get();
        FToolMenuSection& Section = ToolMenus->ExtendMenu(ViewportToolbarName)->FindOrAddSection("Right");
        Section.AddDynamicEntry("Viewport2DZoomDynamic",
            FNewToolMenuSectionDelegate::CreateRaw(this, &FViewport2DZoomModule::AddViewportToggle));
        ToolMenus->RefreshMenuWidget(ViewportToolbarName);
    }

    void AddViewportToggle(FToolMenuSection& Section)
    {
        // This toolbar is generated separately by each SLevelViewport.
        const UUnrealEdViewportToolbarContext* Context = Section.FindContext<UUnrealEdViewportToolbarContext>();
        if (!Context || !Context->Viewport.IsValid())
        {
            return;
        }

        const TWeakPtr<SLevelViewport> Target = StaticCastSharedPtr<SLevelViewport>(Context->Viewport.Pin());
        FToolMenuEntry Entry = FToolMenuEntry::InitToolBarButton("Viewport2DZoom",
            FUIAction(
                FExecuteAction::CreateLambda([this, Target] { ToggleOverlay(Target); }),
                FCanExecuteAction::CreateLambda([this, Target] { return HasOverlay(Target) || GetSource(Target).IsValid(); }),
                FIsActionChecked::CreateLambda([this, Target] { return HasOverlay(Target); })),
            LOCTEXT("ToolbarLabel", "2D View"),
            LOCTEXT("ToolbarTooltip", "Toggle 2D View for this viewport. Wheel or Alt + right-drag to zoom, middle-drag or Alt + left-drag to pan, F to reset."),
            TAttribute<FSlateIcon>(),
            EUserInterfaceActionType::ToggleButton);
        Entry.InsertPosition = FToolMenuInsert("Camera", EToolMenuInsertType::Before);
        Entry.ToolBarData.ResizeParams.ClippingPriority = 800;
        Entry.ToolBarData.OptionsDropdownData = MakeShared<FToolMenuEntryOptionsDropdownData>();
        Entry.ToolBarData.OptionsDropdownData->ToolTip =
            MenuText(LOCTEXT("SettingsTooltip", "2D View settings"), LOCTEXT("SettingsTooltipZh", "2D View 设置"));
        Entry.ToolBarData.OptionsDropdownData->MenuContentGenerator =
            FOnGetContent::CreateLambda([this, Target] { return MakeSettingsMenu(Target); });
        Section.AddEntry(Entry);
    }

    static FString GetSettingsKey(const SLevelViewport& Viewport)
    {
        return FString::Printf(TEXT("MaximumRenderPercentage.%s"), *Viewport.GetConfigKey().ToString());
    }

    int32 GetMaximumPercentage(const TWeakPtr<SLevelViewport>& Target) const
    {
        int32 Value = FViewport2DZoomResolution::DefaultMaximumPercentage;
        if (const TSharedPtr<SLevelViewport> Viewport = Target.Pin())
        {
            if (Viewport->GetConfigKey().IsNone() || !GConfig)
            {
                if (const int32* SessionValue = SessionMaximums.Find(Target))
                {
                    Value = *SessionValue;
                }
            }
            else
            {
                GConfig->GetInt(SettingsSection, *GetSettingsKey(*Viewport), Value, GEditorPerProjectIni);
            }
        }
        return FMath::Clamp(Value, FViewport2DZoomResolution::MinimumPercentage, FViewport2DZoomResolution::MaximumPercentage);
    }

    void SetMaximumPercentage(const TWeakPtr<SLevelViewport>& Target, int32 Value)
    {
        const TSharedPtr<SLevelViewport> Viewport = Target.Pin();
        Value = FMath::Clamp(Value, FViewport2DZoomResolution::MinimumPercentage, FViewport2DZoomResolution::MaximumPercentage);
        if (!Viewport || Value == GetMaximumPercentage(Target))
        {
            return;
        }

        if (Viewport->GetConfigKey().IsNone() || !GConfig)
        {
            SessionMaximums.Add(Target, Value);
        }
        else
        {
            GConfig->SetInt(SettingsSection, *GetSettingsKey(*Viewport), Value, GEditorPerProjectIni);
        }

        if (FActiveViewport* Active = Overlays.Find(Target))
        {
            Active->Resolution->SetMaximumPercentage(Value);
            Viewport->GetLevelViewportClient().Invalidate(false, false);
        }
    }

    FText GetCurrentPercentageText(const TWeakPtr<SLevelViewport>& Target) const
    {
        if (const FActiveViewport* Active = Overlays.Find(Target))
        {
            const TOptional<double> Current = Active->Resolution->GetLastRenderPercentage();
            return Current.IsSet() ? FormatPercentage(Current.GetValue()) :
                MenuText(LOCTEXT("AwaitingRenderEn", "Waiting for a frame"), LOCTEXT("AwaitingRender", "等待读数"));
        }
        if (const TSharedPtr<SLevelViewport> Viewport = Target.Pin())
        {
            return FormatPercentage(FViewport2DZoomResolution::GetNativePercentage(*Viewport));
        }
        return FText::GetEmpty();
    }

    void SetAdjustRenderPercentage(bool bAdjust)
    {
        bAdjustRenderPercentage = bAdjust;
        if (GConfig)
        {
            GConfig->SetBool(SettingsSection, AdjustRenderPercentageKey, bAdjust, GEditorPerProjectIni);
        }
        for (const auto& Entry : Overlays)
        {
            Entry.Value.Resolution->SetAdjustmentEnabled(bAdjust);
            if (const TSharedPtr<SLevelViewport> Viewport = Entry.Key.Pin())
            {
                Viewport->GetLevelViewportClient().Invalidate(false, false);
            }
        }
    }

    TSharedRef<SWidget> MakeSettingsMenu(const TWeakPtr<SLevelViewport>& Target)
    {
        const FSlateFontInfo MenuFont = FAppStyle::GetFontStyle("MenuItem.Font");
        return SNew(SBox)
            .MinDesiredWidth(260.0f)
            .Padding(FMargin(8.0f, 5.0f))
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot()
                .AutoHeight()
                [
                    SNew(SCheckBox)
                        .IsChecked_Lambda([this] { return bAdjustRenderPercentage ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                        .OnCheckStateChanged_Lambda([this](ECheckBoxState State) { SetAdjustRenderPercentage(State == ECheckBoxState::Checked); })
                    [
                        SNew(STextBlock).Font(MenuFont)
                            .Text(MenuText(LOCTEXT("AdjustRenderPercentage", "Adjust render percentage"),
                                LOCTEXT("AdjustRenderPercentageZh", "启用渲染百分比调整")))
                    ]
                ]
                + SVerticalBox::Slot()
                .AutoHeight()
                .Padding(24.0f, 4.0f, 0.0f, 4.0f)
                [
                    SNew(SHorizontalBox)
                    .IsEnabled_Lambda([this] { return bAdjustRenderPercentage; })
                    + SHorizontalBox::Slot()
                    .FillWidth(1.0f)
                    .VAlign(VAlign_Center)
                    .Padding(0.0f, 0.0f, 8.0f, 0.0f)
                    [
                        SNew(STextBlock).Font(MenuFont)
                            .Text(MenuText(LOCTEXT("MaximumRenderPercentage", "Maximum render (%)"),
                                LOCTEXT("MaximumRenderPercentageZh", "最大渲染百分比（%）")))
                    ]
                    + SHorizontalBox::Slot()
                    .AutoWidth()
                    [
                        SNew(SBox).WidthOverride(78.0f)
                        [
                            SNew(SBorder)
                            .BorderImage(FAppStyle::GetBrush("Menu.WidgetBorder"))
                            .Padding(FMargin(1.0f))
                            [
                                SNew(SSpinBox<int32>)
                                .Style(&FAppStyle::Get(), "Menu.SpinBox")
                                .Font(MenuFont)
                                .MinValue(FViewport2DZoomResolution::MinimumPercentage)
                                .MaxValue(FViewport2DZoomResolution::MaximumPercentage)
                                .Value_Lambda([this, Target] { return GetMaximumPercentage(Target); })
                                .OnValueChanged_Lambda([this, Target](int32 Value) { SetMaximumPercentage(Target, Value); })
                            ]
                        ]
                    ]
                ]
                + SVerticalBox::Slot()
                .AutoHeight()
                .Padding(24.0f, 0.0f, 0.0f, 4.0f)
                [
                    SNew(STextBlock).Font(MenuFont)
                        .Visibility_Lambda([this] { return bAdjustRenderPercentage ? EVisibility::Visible : EVisibility::Collapsed; })
                        .Text_Lambda([this, Target] {
                            return FText::Format(MenuText(LOCTEXT("CurrentRenderPercentage", "Current render percentage  {0}"),
                                LOCTEXT("CurrentRenderPercentageZh", "当前渲染百分比  {0}")),
                                GetCurrentPercentageText(Target));
                        })
                ]
                + SVerticalBox::Slot()
                .AutoHeight()
                .Padding(0.0f, 4.0f)
                [
                    SNew(SSeparator)
                ]
                + SVerticalBox::Slot()
                .AutoHeight()
                .Padding(0.0f, 0.0f, 0.0f, 4.0f)
                [
                    SNew(SCheckBox)
                        .IsChecked_Lambda([this] { return bLockPanAtOriginalFraming ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                        .OnCheckStateChanged_Lambda([this](ECheckBoxState State) {
                            bLockPanAtOriginalFraming = State == ECheckBoxState::Checked;
                            if (GConfig)
                            {
                                GConfig->SetBool(SettingsSection, LockPanAtOriginalFramingKey, bLockPanAtOriginalFraming, GEditorPerProjectIni);
                            }
                            for (const auto& Entry : Overlays)
                            {
                                Entry.Value.Input->SetLockPanAtOriginalFraming(bLockPanAtOriginalFraming);
                            }
                        })
                    [
                        SNew(STextBlock).Font(MenuFont)
                            .Text(MenuText(LOCTEXT("LockPanAtOriginalFraming", "Lock pan at original framing"),
                                LOCTEXT("LockPanAtOriginalFramingZh", "原始构图时锁定平移")))
                    ]
                ]
                + SVerticalBox::Slot()
                .AutoHeight()
                [
                    SNew(SCheckBox)
                        .IsChecked_Lambda([this] { return bFreezeWhileDragging ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                        .OnCheckStateChanged_Lambda([this](ECheckBoxState State) {
                            bFreezeWhileDragging = State == ECheckBoxState::Checked;
                            if (GConfig)
                            {
                                GConfig->SetBool(SettingsSection, FreezeWhileDraggingKey, bFreezeWhileDragging, GEditorPerProjectIni);
                            }
                            for (const auto& Entry : Overlays)
                            {
                                Entry.Value.Input->SetFreezeWhileDragging(bFreezeWhileDragging);
                            }
                        })
                    [
                        SNew(STextBlock).Font(MenuFont)
                            .Text(MenuText(LOCTEXT("FreezeWhileDragging", "Freeze viewport while dragging"),
                                LOCTEXT("FreezeWhileDraggingZh", "拖动时冻结画面")))
                    ]
                ]
            ];
    }

    static TSharedPtr<SViewport> GetSource(const TWeakPtr<SLevelViewport>& Target)
    {
        const TSharedPtr<SLevelViewport> Viewport = Target.Pin();
        if (!Viewport || !GEditor || GEditor->IsPlaySessionInProgress())
        {
            return nullptr;
        }

        const TSharedPtr<SViewport> Source = Viewport->GetViewportWidget().Pin();
        return Source && !Source->ShouldRenderDirectly() && Source->GetViewportInterface().IsValid()
            ? Source : nullptr;
    }

    bool HasOverlay(const TWeakPtr<SLevelViewport>& Target) const
    {
        return Overlays.Contains(Target);
    }

    bool PruneOverlays(float)
    {
        TArray<TWeakPtr<SLevelViewport>> StaleViewports;
        for (const auto& Entry : Overlays)
        {
            if (!Entry.Key.IsValid() || !Entry.Value.Input->IsAttached())
            {
                StaleViewports.Add(Entry.Key);
            }
        }

        for (const TWeakPtr<SLevelViewport>& Target : StaleViewports)
        {
            CloseOverlay(Target);
            if (!Target.IsValid())
            {
                SessionMaximums.Remove(Target);
            }
        }
        return true;
    }

    void ToggleOverlay(const TWeakPtr<SLevelViewport>& Target)
    {
        PruneOverlays(0.0f);

        if (HasOverlay(Target))
        {
            CloseOverlay(Target);
            return;
        }

        const TSharedPtr<SLevelViewport> Viewport = Target.Pin();
        const TSharedPtr<SViewport> Source = GetSource(Target);
        if (!Viewport || !Source)
        {
            return;
        }

        const TSharedPtr<ISlateViewport> Native = Source->GetViewportInterface().Pin();
        if (!Native)
        {
            return;
        }

        // Find the outer overlay above Sequencer's aspect-ratio layout without
        // depending on the private LevelSequenceEditor widget classes.
        static const FName CanvasType(TEXT("SPreArrangedBox"));
        static const FName OverlayType(TEXT("SOverlay"));
        TSharedPtr<SWidget> CinematicCanvas;
        TSharedPtr<SOverlay> CinematicHost;
        for (TSharedPtr<SWidget> Parent = Source->GetParentWidget(); Parent; Parent = Parent->GetParentWidget())
        {
            if (Parent->GetType() == CanvasType)
            {
                CinematicCanvas = Parent;
            }
            else if (CinematicCanvas && Parent->GetType() == OverlayType)
            {
                CinematicHost = StaticCastSharedPtr<SOverlay>(Parent);
                break;
            }
        }

        const TSharedRef<SViewport2DZoom> Overlay = SNew(SViewport2DZoom, Source.ToSharedRef())
            .CinematicCanvas(CinematicHost ? TWeakPtr<SWidget>(CinematicCanvas) : TWeakPtr<SWidget>())
            .RenderPercentage_Lambda([this, Target] {
                return bAdjustRenderPercentage ? GetCurrentPercentageText(Target) : FText::GetEmpty();
            })
            .OnZoomChanged(FSimpleDelegate::CreateLambda([Target] {
                if (const TSharedPtr<SLevelViewport> ZoomedViewport = Target.Pin())
                {
                    ZoomedViewport->GetLevelViewportClient().Invalidate(false, false);
                }
            }));
        const TSharedPtr<FViewport2DZoomInput> Input = MakeShared<FViewport2DZoomInput>(
            Source.ToSharedRef(), Native.ToSharedRef(), Overlay);
        Input->SetFreezeWhileDragging(bFreezeWhileDragging);
        Input->SetLockPanAtOriginalFraming(bLockPanAtOriginalFraming);
        TSharedPtr<SWidget> CinematicInputMargins;
        if (CinematicHost)
        {
            CinematicHost->AddSlot()[Overlay];
            CinematicInputMargins = MakeCinematicMarginInput(CinematicHost, CinematicCanvas, Source, Input);
            CinematicHost->AddSlot()[CinematicInputMargins.ToSharedRef()];
        }
        else
        {
            Viewport->AddOverlayWidget(Overlay);
        }
        const TSharedRef<FViewport2DZoomResolution, ESPMode::ThreadSafe> Resolution =
            FSceneViewExtensions::NewExtension<FViewport2DZoomResolution>(
                Viewport.ToSharedRef(), Overlay, GetMaximumPercentage(Target));
        Resolution->SetAdjustmentEnabled(bAdjustRenderPercentage);
        Overlays.Add(Target, FActiveViewport{Input, Resolution, CinematicHost, CinematicInputMargins});
        Source->SetViewportInterface(Input.ToSharedRef());
        FSlateApplication::Get().SetKeyboardFocus(Source, EFocusCause::SetDirectly);
    }

    void CloseOverlay(const TWeakPtr<SLevelViewport>& Target)
    {
        FActiveViewport Active;
        if (!Overlays.RemoveAndCopyValue(Target, Active))
        {
            return;
        }
        Active.Resolution->Disable();
        Active.Input->Restore();
        if (const TSharedPtr<SOverlay> CinematicHost = Active.CinematicHost.Pin())
        {
            CinematicHost->RemoveSlot(Active.Input->GetOverlay());
            CinematicHost->RemoveSlot(Active.CinematicInputMargins.ToSharedRef());
        }
        if (const TSharedPtr<SLevelViewport> Viewport = Target.Pin())
        {
            if (!Active.CinematicHost.IsValid())
            {
                Viewport->RemoveOverlayWidget(Active.Input->GetOverlay());
            }
            Viewport->GetLevelViewportClient().Invalidate(false, false);
        }
    }

    void CloseAllOverlays()
    {
        TArray<TWeakPtr<SLevelViewport>> Viewports;
        Overlays.GenerateKeyArray(Viewports);
        for (const TWeakPtr<SLevelViewport>& Viewport : Viewports)
        {
            CloseOverlay(Viewport);
        }
    }

    FTSTicker::FDelegateHandle CleanupHandle;
    bool bFreezeWhileDragging = false;
    bool bLockPanAtOriginalFraming = true;
    bool bAdjustRenderPercentage = false;
    FDelegateHandle PreBeginPIEHandle;
    TMap<TWeakPtr<SLevelViewport>, FActiveViewport> Overlays;
    TMap<TWeakPtr<SLevelViewport>, int32> SessionMaximums;
};

IMPLEMENT_MODULE(FViewport2DZoomModule, Viewport2DZoom)

#undef LOCTEXT_NAMESPACE
