// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TitleBar.h"
#include "TitleBarTemplateSettings.h"
#include "TitleBarAutomationPeer.h"
#include "ResourceAccessor.h"

TitleBar::TitleBar()
{
    SetValue(s_TemplateSettingsProperty, winrt::make<::TitleBarTemplateSettings>());

    SetDefaultStyleKey(this);

    m_sizeChangedRevoker = SizeChanged(winrt::auto_revoke, { this, &TitleBar::OnSizeChanged });
    m_flowDirectionChangedRevoker = RegisterPropertyChanged(*this, winrt::FrameworkElement::FlowDirectionProperty(), { this, &TitleBar::OnFlowDirectionChanged });
}

TitleBar::~TitleBar()
{
    m_sizeChangedRevoker.revoke();
    m_flowDirectionChangedRevoker.revoke();

    if (m_inputActivationChangedToken.value)
    {
        if (const auto window = winrt::Window::Current())
        {
            window.Activated(m_inputActivationChangedToken);
        }
        m_inputActivationChangedToken.value = 0;
    }

    const auto appWindow = winrt::ApplicationView::GetForCurrentView();
    if (appWindow)
    {
        // Safely restore default if the window title still matches what we last applied
        ResetTitle(Title());
    }

    if (const auto window = winrt::Window::Current())
    {
        window.SetTitleBar(nullptr);
    }

    if (const auto appView = winrt::ApplicationView::GetForCurrentView())
    {
        if (const auto titleBar = appView.TitleBar())
        {
            titleBar.ButtonBackgroundColor(m_oldTitleBarButtonBackgroundColor);
            titleBar.ButtonInactiveBackgroundColor(m_oldTitleBarButtonInactiveBackgroundColor);
        }
    }

    if (const auto currentView = winrt::CoreApplication::GetCurrentView())
    {
        if (const auto coreTitleBar = currentView.TitleBar())
        {
            if (m_layoutMetricsChangedToken.value)
            {
                coreTitleBar.LayoutMetricsChanged(m_layoutMetricsChangedToken);
                m_layoutMetricsChangedToken.value = 0;
            }
            coreTitleBar.ExtendViewIntoTitleBar(false);
        }
    }
}

winrt::AutomationPeer TitleBar::OnCreateAutomationPeer()
{
    return winrt::make<TitleBarAutomationPeer>(*this);
}

void TitleBar::OnApplyTemplate()
{
    __super::OnApplyTemplate();

    winrt::IControlProtected controlProtected{ *this };

    m_leftPaddingColumn.set(GetTemplateChildT<winrt::ColumnDefinition>(s_leftPaddingColumnName, controlProtected));
    m_rightPaddingColumn.set(GetTemplateChildT<winrt::ColumnDefinition>(s_rightPaddingColumnName, controlProtected));

    if (const auto window = winrt::Window::Current())
    {
        m_inputActivationChangedToken = window.Activated({ this, &TitleBar::OnInputActivationChanged });
    }

    if (const auto currentView = winrt::CoreApplication::GetCurrentView())
    {
        if (const auto coreTitleBar = currentView.TitleBar())
        {
            coreTitleBar.ExtendViewIntoTitleBar(true);
            m_layoutMetricsChangedToken = coreTitleBar.LayoutMetricsChanged({ this, &TitleBar::OnLayoutMetricsChanged });
        }
    }

    if (const auto appView = winrt::ApplicationView::GetForCurrentView())
    {
        if (const auto titleBar = appView.TitleBar())
        {
            m_oldTitleBarButtonBackgroundColor = titleBar.ButtonBackgroundColor();
            m_oldTitleBarButtonInactiveBackgroundColor = titleBar.ButtonInactiveBackgroundColor();

            titleBar.ButtonBackgroundColor(winrt::Colors::Transparent());
            titleBar.ButtonInactiveBackgroundColor(winrt::Colors::Transparent());
        }
    }

    if (const auto window = winrt::Window::Current())
    {
        if (const auto dragRegion = GetTemplateChildT<winrt::UIElement>(s_dragRegionPartName, controlProtected))
        {
            window.SetTitleBar(dragRegion);
        }
        else
        {
            window.SetTitleBar(nullptr);
        }
    }

    UpdateHeight();
    UpdatePadding();
    UpdateIcon();
    UpdateBackButton();
    UpdatePaneToggleButton();
    UpdateTitle();
    UpdateSubtitle();
    UpdateLeftHeader();
    UpdateContent();
    UpdateRightHeader();
}

void TitleBar::HandleTitleChange(const winrt::hstring& oldTitle, const winrt::hstring& newTitle)
{
    // If transitioning from non-empty to empty, prefer ResetTitle to avoid overwriting external titles.
    if (!oldTitle.empty() && newTitle.empty())
    {
        ResetTitle(oldTitle);
        GoToState(s_titleTextCollapsedVisualStateName, false);
    }
    else
    {
        UpdateTitle();
    }
}

void TitleBar::OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    winrt::IDependencyProperty property = args.Property();

    if (property == s_IsBackButtonVisibleProperty)
    {
        UpdateBackButton();
    }
    else if (property == s_IsPaneToggleButtonVisibleProperty)
    {
        UpdatePaneToggleButton();
    }
    else if (property == s_IconSourceProperty)
    {
        UpdateIcon();
    }
    else if (property == s_TitleProperty)
    {
        const auto oldTitle = winrt::unbox_value_or<winrt::hstring>(args.OldValue(), L"");
        const auto newTitle = Title();

        HandleTitleChange(oldTitle, newTitle);
    }
    else if (property == s_SubtitleProperty)
    {
        UpdateSubtitle();
    }
    else if (property == s_LeftHeaderProperty)
    {
        UpdateLeftHeader();
    }
    else if (property == s_ContentProperty)
    {
        UpdateContent();
    }
    else if (property == s_RightHeaderProperty)
    {
        UpdateRightHeader();
    }
}

void TitleBar::GoToState(std::wstring_view const& stateName, bool useTransitions)
{
    winrt::VisualStateManager::GoToState(*this, stateName, useTransitions);
}

void TitleBar::OnSizeChanged(const winrt::IInspectable& sender, const winrt::SizeChangedEventArgs& args)
{
    if (Content() != nullptr)
    {
        const auto contentArea = m_contentArea.get();
        const auto contentAreaGrid = m_contentAreaGrid.get();

        if (contentArea && contentAreaGrid)
        {
            if (!m_compactModeThresholdWidth && contentArea.DesiredSize().Width >= contentAreaGrid.ActualWidth())
            {
                m_compactModeThresholdWidth = args.NewSize().Width;
                m_isCompact = true;
                GoToState(s_compactVisualStateName, false);
            }
            else if (m_isCompact && args.NewSize().Width >= m_compactModeThresholdWidth)
            {
                m_compactModeThresholdWidth = 0.0;
                m_isCompact = false;
                GoToState(s_expandedVisualStateName, false);
                UpdateTitle();
                UpdateSubtitle();
            }
        }
    }
}

void TitleBar::OnFlowDirectionChanged(const winrt::DependencyObject& /*sender*/, const winrt::DependencyProperty& /*args*/)
{
    UpdatePadding();
}

void TitleBar::OnLayoutMetricsChanged(winrt::CoreApplicationViewTitleBar const& sender, winrt::IInspectable const& /*args*/)
{
    UpdatePadding();
}

void TitleBar::OnInputActivationChanged(const winrt::IInspectable& sender, const winrt::WindowActivatedEventArgs& args)
{
    bool isDeactivated = args.WindowActivationState() == winrt::CoreWindowActivationState::Deactivated;

    if (IsBackButtonVisible() && IsBackButtonEnabled())
    {
        GoToState(isDeactivated ? s_backButtonDeactivatedVisualStateName : s_backButtonVisibleVisualStateName, false);
    }

    if (IsPaneToggleButtonVisible())
    {
        GoToState(isDeactivated ? s_paneToggleButtonDeactivatedVisualStateName : s_paneToggleButtonVisibleVisualStateName, false);
    }

    if (IconSource() != nullptr)
    {
        GoToState(isDeactivated ? s_iconDeactivatedVisualStateName : s_iconVisibleVisualStateName, false);
    }

    if (!Title().empty())
    {
        if (!m_isCompact)
        {
            GoToState(isDeactivated ? s_titleTextDeactivatedVisualStateName : s_titleTextVisibleVisualStateName, false);
        }
    }

    if (!Subtitle().empty())
    {
        if (!m_isCompact)
        {
            GoToState(isDeactivated ? s_subtitleTextDeactivatedVisualStateName : s_subtitleTextVisibleVisualStateName, false);
        }
    }

    if (LeftHeader() != nullptr)
    {
        GoToState(isDeactivated ? s_leftHeaderDeactivatedVisualStateName : s_leftHeaderVisibleVisualStateName, false);
    }

    if (Content() != nullptr)
    {
        GoToState(isDeactivated ? s_contentDeactivatedVisualStateName : s_contentVisibleVisualStateName, false);
    }

    if (RightHeader() != nullptr)
    {
        GoToState(isDeactivated ? s_rightHeaderDeactivatedVisualStateName : s_rightHeaderVisibleVisualStateName, false);
    }
}

void TitleBar::OnBackButtonClick(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    m_backRequestedEventSource(*this, nullptr);
}

void TitleBar::OnPaneToggleButtonClick(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    m_paneToggleRequestedEventSource(*this, nullptr);
}

void TitleBar::UpdateIcon()
{
    auto const templateSettings = winrt::get_self<::TitleBarTemplateSettings>(TemplateSettings());
    if (auto const source = IconSource())
    {
        if (!m_iconViewbox.get())
        {
            m_iconViewbox.set(GetTemplateChildT<winrt::FrameworkElement>(s_iconViewboxPartName, *this));
        }
        templateSettings->IconElement(SharedHelpers::MakeIconElementFrom(source));
        GoToState(s_iconVisibleVisualStateName, false);
    }
    else
    {
        templateSettings->IconElement(nullptr);
        GoToState(s_iconCollapsedVisualStateName, false);
    }
}

void TitleBar::UpdateBackButton()
{
    if (IsBackButtonVisible())
    {
        if (!m_backButton.get())
        {
            LoadBackButton();
        }

        GoToState(s_backButtonVisibleVisualStateName, false);
    }
    else
    {
        GoToState(s_backButtonCollapsedVisualStateName, false);
    }

    UpdateLeftHeaderSpacing();
}

void TitleBar::UpdatePaneToggleButton()
{
    if (IsPaneToggleButtonVisible())
    {
        if (!m_paneToggleButton.get())
        {
            LoadPaneToggleButton();
        }

        GoToState(s_paneToggleButtonVisibleVisualStateName, false);
    }
    else
    {
        GoToState(s_paneToggleButtonCollapsedVisualStateName, false);
    }

    UpdateLeftHeaderSpacing();
}

void TitleBar::UpdateHeight()
{
    GoToState((Content() == nullptr && LeftHeader() == nullptr && RightHeader() == nullptr) ?
        s_compactHeightVisualStateName : s_expandedHeightVisualStateName,
        false);
}

void TitleBar::UpdatePadding()
{
    const auto appWindow = winrt::CoreApplication::GetCurrentView();
    if (appWindow)
    {
        // TODO 50724421: Bind to appTitleBar Left and Right inset changed event.
        if (const auto appTitleBar = appWindow.TitleBar())
        {
            if (const auto leftColumn = m_leftPaddingColumn.get())
            {
                const auto leftColumnInset =
                    FlowDirection() == winrt::FlowDirection::LeftToRight ?
                    appTitleBar.SystemOverlayLeftInset() :
                    appTitleBar.SystemOverlayRightInset();

                leftColumn.Width(winrt::GridLengthHelper::FromPixels(leftColumnInset));
            }

            if (const auto rightColumn = m_rightPaddingColumn.get())
            {
                const auto rightColumnInset =
                    FlowDirection() == winrt::FlowDirection::LeftToRight ?
                    appTitleBar.SystemOverlayRightInset() :
                    appTitleBar.SystemOverlayLeftInset();

                rightColumn.Width(winrt::GridLengthHelper::FromPixels(rightColumnInset));
            }
        }
    }
}

void TitleBar::UpdateTitle()
{
    const winrt::hstring titleText = Title();

    const auto appWindow = winrt::ApplicationView::GetForCurrentView();

    // Capture default title once.
    if (appWindow && !m_hasDefaultAppWindowTitle)
    {
        m_defaultAppWindowTitle = appWindow.Title();
        m_hasDefaultAppWindowTitle = true;
    }

    if (titleText.empty())
    {
        // Do not set appWindow.Title here. Reset is handled by ResetTitle via OnPropertyChanged.
        GoToState(s_titleTextCollapsedVisualStateName, false);
        return;
    }

    // Only set the window title if it actually needs to change.
    if (appWindow)
    {
        const auto currentTitle = appWindow.Title();
        if (currentTitle != titleText)
        {
            appWindow.Title(titleText);
        }
    }

    GoToState(s_titleTextVisibleVisualStateName, false);
}

void TitleBar::ResetTitle(winrt::hstring const& lastAppliedTitle)
{
    if (!m_hasDefaultAppWindowTitle)
    {
        return;
    }

    const auto appWindow = winrt::ApplicationView::GetForCurrentView();
    if (!appWindow)
    {
        return;
    }

    // Restore only if the current title matches what we previously applied
    const auto currentTitle = appWindow.Title();
    if (lastAppliedTitle == currentTitle && currentTitle != m_defaultAppWindowTitle)
    {
        appWindow.Title(m_defaultAppWindowTitle);
        m_hasDefaultAppWindowTitle = false;
    }
}

void TitleBar::UpdateSubtitle()
{
    const winrt::hstring subTitleText = Subtitle();

    if (subTitleText.empty())
    {
        GoToState(s_subtitleTextCollapsedVisualStateName, false);
    }
    else
    {
        GoToState(s_subtitleTextVisibleVisualStateName, false);
    }
}

void TitleBar::UpdateLeftHeader()
{
    if (LeftHeader() == nullptr)
    {
        GoToState(s_leftHeaderCollapsedVisualStateName, false);
    }
    else
    {
        if (!m_leftHeaderArea.get())
        {
            m_leftHeaderArea.set(GetTemplateChildT<winrt::FrameworkElement>(s_leftHeaderPresenterPartName, *this));
        }
        GoToState(s_leftHeaderVisibleVisualStateName, false);
    }

    UpdateHeight();
}

void TitleBar::UpdateContent()
{

    if (Content() == nullptr)
    {
        GoToState(s_contentCollapsedVisualStateName, false);
    }
    else
    {
        if (!m_contentArea.get())
        {
            winrt::IControlProtected controlProtected{ *this };

            m_contentAreaGrid.set(GetTemplateChildT<winrt::Grid>(s_contentPresenterGridPartName, controlProtected));
            m_contentArea.set(GetTemplateChildT<winrt::FrameworkElement>(s_contentPresenterPartName, controlProtected));
        }

        GoToState(s_contentVisibleVisualStateName, false);
    }

    UpdateHeight();
}

void TitleBar::UpdateRightHeader()
{
    if (RightHeader() == nullptr)
    {
        GoToState(s_rightHeaderCollapsedVisualStateName, false);
    }
    else
    {
        if (!m_rightHeaderArea.get())
        {
            m_rightHeaderArea.set(GetTemplateChildT<winrt::FrameworkElement>(s_rightHeaderPresenterPartName, *this));
        }
        GoToState(s_rightHeaderVisibleVisualStateName, false);
    }

    UpdateHeight();
}

void TitleBar::UpdateLeftHeaderSpacing()
{
    GoToState(
        IsBackButtonVisible() == IsPaneToggleButtonVisible() ?
        s_defaultSpacingVisualStateName : s_negativeInsetVisualStateName,
        false);
}

void TitleBar::LoadBackButton()
{
    m_backButton.set(GetTemplateChildT<winrt::Button>(s_backButtonPartName, *this));

    if (const auto backButton = m_backButton.get())
    {
        m_backButtonClickRevoker = backButton.Click(winrt::auto_revoke, { this, &TitleBar::OnBackButtonClick });

        // Do localization for the back button
        if (winrt::AutomationProperties::GetName(backButton).empty())
        {
            const auto backButtonName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationBackButtonName);
            winrt::AutomationProperties::SetName(backButton, backButtonName);
        }

        // Setup the tooltip for the back button
        const auto tooltip = winrt::ToolTip();
        const auto backButtonTooltipText = ResourceAccessor::GetLocalizedStringResource(SR_NavigationBackButtonToolTip);
        tooltip.Content(box_value(backButtonTooltipText));
        winrt::ToolTipService::SetToolTip(backButton, tooltip);
    }
}

void TitleBar::LoadPaneToggleButton()
{
    m_paneToggleButton.set(GetTemplateChildT<winrt::Button>(s_paneToggleButtonPartName, *this));

    if (const auto paneToggleButton = m_paneToggleButton.get())
    {
        m_paneToggleButtonClickRevoker = paneToggleButton.Click(winrt::auto_revoke, { this, &TitleBar::OnPaneToggleButtonClick });

        // Do localization for paneToggleButton
        if (winrt::AutomationProperties::GetName(paneToggleButton).empty())
        {
            const auto paneToggleButtonName = ResourceAccessor::GetLocalizedStringResource(SR_NavigationButtonToggleName);
            winrt::AutomationProperties::SetName(paneToggleButton, paneToggleButtonName);
        }

        // Setup the tooltip for the paneToggleButton
        const auto tooltip = winrt::ToolTip();
        tooltip.Content(box_value(winrt::AutomationProperties::GetName(paneToggleButton)));
        winrt::ToolTipService::SetToolTip(paneToggleButton, tooltip);
    }
}
