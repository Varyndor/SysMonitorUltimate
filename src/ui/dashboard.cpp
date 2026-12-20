#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Automation.Peers.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Composition.SystemBackdrops.h>
#include "dashboard.hpp"
#include "../core/history.hpp"
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <commctrl.h>
#include <microsoft.ui.xaml.window.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <tuple>
#include <cwctype>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;
namespace shapes = x::Shapes;

Dashboard::Dashboard(x::Window const& window) : window_(window), monitor_(std::make_shared<Monitor>()), trace_(std::make_shared<TraceSession>()), frames_(std::make_shared<FrameCapture>()) {
    LoadSettings();
}
Dashboard::~Dashboard() {
    try { if (timer_) timer_.Stop(); } catch (...) {}
    try { if (filterTimer_) filterTimer_.Stop(); } catch (...) {}
    if (hwnd_ && IsWindow(hwnd_)) {
        if (trayIconAdded_) RemoveTrayIcon();
        RemoveWindowSubclass(hwnd_, Subclass, 1);
    }
}

void Dashboard::ApplyBackdrop() {
    namespace backdrops = winrt::Microsoft::UI::Composition::SystemBackdrops;
    try {
        if (backdrops::MicaController::IsSupported()) {
            media::MicaBackdrop backdrop;
            backdrop.Kind(dark_ ? backdrops::MicaKind::BaseAlt : backdrops::MicaKind::Base);
            window_.SystemBackdrop(backdrop);
            backdropActive_ = true;
            return;
        }
    } catch (...) {
    }
    try {
        if (backdrops::DesktopAcrylicController::IsSupported()) {
            window_.SystemBackdrop(media::DesktopAcrylicBackdrop());
            backdropActive_ = true;
            return;
        }
    } catch (...) {
    }
    backdropActive_ = false;
}

void Dashboard::RestoreNormalGeometry() {
    if (!hwnd_) return;
    const int currentDpi = std::max(96, static_cast<int>(GetDpiForWindow(hwnd_)));
    if (settings_.dpi > 0 && settings_.dpi != currentDpi) {
        normalWidth_ = MulDiv(normalWidth_, currentDpi, settings_.dpi);
        normalHeight_ = MulDiv(normalHeight_, currentDpi, settings_.dpi);
        if (normalX_ != INT_MIN) normalX_ = MulDiv(normalX_, currentDpi, settings_.dpi);
        if (normalY_ != INT_MIN) normalY_ = MulDiv(normalY_, currentDpi, settings_.dpi);
        settings_.dpi = currentDpi;
    }
    MONITORINFO fallback{sizeof(fallback)};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &fallback)) return;
    const LONG workW = fallback.rcWork.right - fallback.rcWork.left;
    const LONG workH = fallback.rcWork.bottom - fallback.rcWork.top;
    int width = std::clamp(normalWidth_, 320, static_cast<int>(std::max<LONG>(320, workW)));
    int height = std::clamp(normalHeight_, 240, static_cast<int>(std::max<LONG>(240, workH)));
    int x = normalX_;
    int y = normalY_;
    bool place = false;
    if (normalX_ != INT_MIN && normalY_ != INT_MIN) {
        RECT wanted{normalX_, normalY_, normalX_ + width, normalY_ + height};
        HMONITOR monitor = MonitorFromRect(&wanted, MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof(info)};
        if (monitor && GetMonitorInfoW(monitor, &info)) {
            const int monitorW = info.rcWork.right - info.rcWork.left;
            const int monitorH = info.rcWork.bottom - info.rcWork.top;
            width = std::clamp(normalWidth_, 320, std::max(320, monitorW));
            height = std::clamp(normalHeight_, 240, std::max(240, monitorH));
            RECT intersection{};
            RECT work = info.rcWork;
            IntersectRect(&intersection, &wanted, &work);
            const int visibleW = intersection.right - intersection.left;
            const int visibleH = intersection.bottom - intersection.top;
            if (visibleW >= 120 && visibleH >= 60) {
                x = std::clamp(normalX_, static_cast<int>(info.rcWork.left), static_cast<int>(info.rcWork.right) - width);
                y = std::clamp(normalY_, static_cast<int>(info.rcWork.top), static_cast<int>(info.rcWork.bottom) - height);
                place = true;
            }
        }
    }
    if (!place) {
        width = std::min<LONG>(1460, std::max<LONG>(320, workW - 32));
        height = std::min<LONG>(920, std::max<LONG>(240, workH - 28));
        x = fallback.rcWork.left + (workW - width) / 2;
        y = fallback.rcWork.top + (workH - height) / 2;
    }
    SetWindowPos(hwnd_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    normalX_ = x;
    normalY_ = y;
    normalWidth_ = width;
    normalHeight_ = height;
    if (maximized_) ShowWindow(hwnd_, SW_SHOWMAXIMIZED);
}

void Dashboard::SaveWindowGeometry() {
    if (!hwnd_ || compact_ || trayVisible_) return;
    WINDOWPLACEMENT placement{sizeof(placement)};
    if (!GetWindowPlacement(hwnd_, &placement)) return;
    maximized_ = placement.showCmd == SW_SHOWMAXIMIZED;
    RECT normal = placement.rcNormalPosition;
    const int width = normal.right - normal.left;
    const int height = normal.bottom - normal.top;
    if (width >= 320 && height >= 240) {
        normalX_ = normal.left;
        normalY_ = normal.top;
        normalWidth_ = width;
        normalHeight_ = height;
    }
}

void Dashboard::ApplyCompactTopmost() {
    if (!hwnd_ || !compact_) return;
    SetWindowPos(hwnd_, compactTopmost_ ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool Dashboard::IsInteractiveFocus() const {
    if (!root_) return false;
    try {
        const auto root = root_.XamlRoot();
        if (!root) return false;
        const auto focused = x::Input::FocusManager::GetFocusedElement(root);
        if (!focused) return false;
        if (focused.try_as<controls::Control>() != nullptr) return true;
        if (const auto element = focused.try_as<x::UIElement>()) return element.IsTabStop();
        return false;
    } catch (...) {
        return false;
    }
}

void Dashboard::HandleWindowKey(unsigned key) {
    if (key == VK_F5) {
        monitor_->RefreshInventory();
        Update(true);
    } else if (key == VK_ESCAPE) {
        if (page_ == L"İşlem Ayrıntısı") {
            Navigate(L"İşlemler");
        }
    } else if (key == VK_SPACE) {
        if (IsInteractiveFocus()) return;
        monitor_->SetPaused(!monitor_->Paused());
        BuildShell();
    } else if (key == 'F' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        if (searchBox_) {
            searchBox_.Focus(x::FocusState::Programmatic);
        } else if (status_) {
            status_.Text(hstring(Localizer::T(L"Bu sayfada arama yok")));
        }
    }
}

void Dashboard::Open() {
    ApplyBackdrop();
    auto native = window_.as<::IWindowNative>();
    HWND hwnd{};
    native->get_WindowHandle(&hwnd);
    hwnd_ = hwnd;
    if (hwnd_) {
        SetWindowSubclass(hwnd_, Subclass, 1, reinterpret_cast<DWORD_PTR>(this));
        BOOL dark = dark_;
        DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG,
                     reinterpret_cast<LPARAM>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_SHARED)));
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL,
                     reinterpret_cast<LPARAM>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_SHARED)));
        RestoreNormalGeometry();
    }
    BuildShell();
    window_.Title(L"SysMonitor Ultimate");
    window_.Activate();
    const auto dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
    timer_ = dispatcher.CreateTimer();
    timer_.Interval(std::chrono::milliseconds(400));
    timer_.Tick([this](auto&&, auto&&) {
        try {
            if (settingsDirty_) {
                settingsDirty_ = false;
                SaveSettings();
            }
            Update();
        } catch (winrt::hresult_error const& e) {
            if (status_) status_.Text(hstring(Localizer::T(L"Görünüm yenilenemedi") + L" · " + std::wstring(e.message())));
        }
    });
    filterTimer_ = dispatcher.CreateTimer();
    filterTimer_.Interval(std::chrono::milliseconds(150));
    filterTimer_.IsRepeating(false);
    filterTimer_.Tick([this](auto&&, auto&&) {
        filter_ = pendingFilter_;
        offset_ = 0;
        UpdateTable();
    });
    timer_.Start();
    window_.Closed([this](auto&&, auto&&) {
        if (timer_) timer_.Stop();
        if (filterTimer_) filterTimer_.Stop();
        SaveWindowGeometry();
        SaveSettings();
        if (hwnd_ && IsWindow(hwnd_)) {
            if (trayIconAdded_) RemoveTrayIcon();
            RemoveWindowSubclass(hwnd_, Subclass, 1);
            hwnd_ = nullptr;
        }
        frames_->Cancel();
        trace_->Stop();
        monitor_->Stop();
        frames_->Stop();
        trace_->Shutdown();
    });
}

void Dashboard::BuildShell() {
    auto highContrastPalette=[]{
        auto sys=[](int index){const COLORREF c=GetSysColor(index);return theme::RGBc(GetRValue(c),GetGValue(c),GetBValue(c));};
        const auto window=sys(COLOR_WINDOW),text=sys(COLOR_WINDOWTEXT),highlight=sys(COLOR_HIGHLIGHT),face=sys(COLOR_BTNFACE);
        return Palette{window,window,window,face,text,text,text,highlight,highlight,highlight,highlight,highlight,highlight};
    };
    HIGHCONTRASTW contrast{sizeof(contrast)};
    const bool highContrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0)&&(contrast.dwFlags&HCF_HIGHCONTRASTON);
    palette_ = highContrast ? highContrastPalette() : dark_ ? Palette{theme::RGBc(11, 18, 28), theme::RGBc(13, 24, 37), theme::RGBc(19, 31, 45), theme::RGBc(26, 43, 60), theme::RGBc(38, 58, 76), theme::RGBc(238, 246, 251), theme::RGBc(150, 174, 193), theme::RGBc(91, 227, 216), theme::RGBc(183, 155, 255), theme::RGBc(91, 173, 252), theme::RGBc(75, 219, 166), theme::RGBc(247, 184, 100), theme::RGBc(68, 204, 228)}
                        : Palette{theme::RGBc(238, 244, 248), theme::RGBc(245, 250, 252), theme::RGBc(255, 255, 255), theme::RGBc(226, 239, 243), theme::RGBc(207, 222, 230), theme::RGBc(18, 39, 55), theme::RGBc(77, 102, 119), theme::RGBc(0, 112, 121), theme::RGBc(119, 76, 194), theme::RGBc(20, 103, 189), theme::RGBc(9, 132, 93), theme::RGBc(175, 100, 20), theme::RGBc(1, 130, 154)};
    root_ = Grid();
    auto background = Brush(palette_.background);
    if (backdropActive_) background.Opacity(0.88);
    root_.Background(background);
    root_.RequestedTheme(highContrast ? ElementTheme::Default : (dark_ ? ElementTheme::Dark : ElementTheme::Light));
    root_.ColumnDefinitions().Append(theme::Col(compact_ ? 0 : 216, GridUnitType::Pixel));
    root_.ColumnDefinitions().Append(theme::Col(1));
    auto sideGrid = Grid();
    sideGrid.Background(Brush(palette_.side));
    sideGrid.BorderBrush(Brush(palette_.edge));
    sideGrid.BorderThickness({0, 0, 1, 0});
    sideGrid.RowDefinitions().Append(theme::Row(82, GridUnitType::Pixel));
    sideGrid.RowDefinitions().Append(theme::Row(1));
    sideGrid.RowDefinitions().Append(theme::Row(64, GridUnitType::Pixel));
    auto brand = Stack(true, 11);
    brand.VerticalAlignment(VerticalAlignment::Center);
    brand.Margin({15, 0, 10, 0});
    if (!brandImage_) {
        auto native = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 64, 64, LR_SHARED));
        brandImage_ = CreateHIconBitmap(native, 64);
    }
    Image mark;
    mark.Width(44);
    mark.Height(44);
    mark.Source(brandImage_);
    brand.Children().Append(mark);
    auto brandText = Stack(false, 1);
    brandText.VerticalAlignment(VerticalAlignment::Center);
    auto wordmark = Text(L"SysMonitor", 19, false, 700);
    brandText.Children().Append(wordmark);
    auto ultimate = Text(L"ULTIMATE", 10, false, 700);
    ultimate.Foreground(Brush(palette_.accent));
    ultimate.CharacterSpacing(170);
    brandText.Children().Append(ultimate);
    brand.Children().Append(brandText);
    sideGrid.Children().Append(brand);
    nav_ = Stack(false, 1);
    nav_.Padding({10, 0, 10, 12});
    navButtons_.clear();
    navLabels_.clear();
    navIcons_.clear();
    struct NavEntry {
        const wchar_t* name;
        const wchar_t* glyph;
    };
    const std::vector<std::pair<const wchar_t*, std::vector<NavEntry>>> sections = {
        {L"İZLEME", {{L"Genel Bakış", L"\uE80F"}, {L"CPU", L"\uE964"}, {L"RAM", L"\uE950"}, {L"GPU", L"\uE7F4"}, {L"Depolama", L"\uEDA2"}, {L"Ağ", L"\uE968"}, {L"Sensörler", L"\uE9CA"}}},
        {L"SİSTEM", {{L"İşlemler", L"\uE8FD"}, {L"Donanım", L"\uE770"}, {L"Aygıtlar", L"\uE772"}, {L"Windows", L"\uE783"}, {L"Servisler", L"\uE9D5"}, {L"Sürücüler", L"\uE7F8"}, {L"Yazılımlar", L"\uE74C"}, {L"Zamanlanmış görevler", L"\uE823"}, {L"Güncellemeler", L"\uE895"}, {L"Güvenlik", L"\uE72E"}}},
        {L"ANALİZ", {{L"Bağlantılar", L"\uE71B"}, {L"Olaylar", L"\uE7C3"}, {L"Alarmlar", L"\uEA8F"}, {L"Geçmiş", L"\uE81C"}, {L"Kare analizi", L"\uE9D9"}, {L"Tanılama", L"\uE7AD"}}}
    };
    for (const auto& [section, entries] : sections) {
        auto groupLabel = Text(section, 11, true, 650);
        groupLabel.CharacterSpacing(80);
        groupLabel.Margin({10, 8, 0, 3});
        x::Automation::AutomationProperties::SetHeadingLevel(groupLabel, x::Automation::Peers::AutomationHeadingLevel::Level2);
        nav_.Children().Append(groupLabel);
        for (const auto& entry : entries) {
            std::wstring key = entry.name;
            auto button = Button(key, [this, key] { Navigate(key); });
            button.HorizontalAlignment(HorizontalAlignment::Stretch);
            button.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            button.Padding({10, 4, 8, 4});
            button.Height(29);
            button.MinHeight(29);
            auto contents = Stack(true, 10);
            auto color = key == page_ ? palette_.accent : palette_.muted;
            auto glyph = Icon(entry.glyph, color, 15);
            glyph.Width(20);
            contents.Children().Append(glyph);
            auto label = Text(key, 13, false, key == page_ ? 650 : 450);
            label.Foreground(Brush(key == page_ ? palette_.accent : palette_.fg));
            label.VerticalAlignment(VerticalAlignment::Center);
            contents.Children().Append(label);
            button.Content(contents);
            button.Background(Brush(key == page_ ? palette_.secondary : palette_.side));
            button.BorderBrush(Brush(key == page_ ? palette_.accent : palette_.side));
            button.BorderThickness({key == page_ ? 3.0 : 0.0, 0, 0, 0});
            nav_.Children().Append(button);
            navButtons_.emplace(key, button);
            navLabels_.emplace(key, label);
            navIcons_.emplace(key, glyph);
        }
    }
    auto sideScroll = ScrollViewer();
    sideScroll.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
    sideScroll.HorizontalScrollBarVisibility(ScrollBarVisibility::Disabled);
    sideScroll.Content(nav_);
    Grid::SetRow(sideScroll, 1);
    sideGrid.Children().Append(sideScroll);
    auto settings = Button(L"Ayarlar", [this] { Navigate(L"Ayarlar"); });
    settings.HorizontalAlignment(HorizontalAlignment::Stretch);
    settings.HorizontalContentAlignment(HorizontalAlignment::Left);
    settings.Margin({10, 9, 10, 13});
    settings.Padding({12, 9, 12, 9});
    settings.Background(Brush(page_ == L"Ayarlar" ? palette_.secondary : palette_.side));
    auto sc = Stack(true, 10);
    sc.Children().Append(Icon(L"\uE713", page_ == L"Ayarlar" ? palette_.accent : palette_.muted, 17));
    sc.Children().Append(Text(L"Ayarlar", 13, false, 550));
    settings.Content(sc);
    navButtons_.emplace(L"Ayarlar", settings);
    Grid::SetRow(settings, 2);
    sideGrid.Children().Append(settings);
    root_.Children().Append(sideGrid);
    auto area = Grid();
    area.RowDefinitions().Append(theme::Row(56, GridUnitType::Pixel));
    area.RowDefinitions().Append(theme::Row(1));
    area.RowDefinitions().Append(theme::Row(30, GridUnitType::Pixel));
    Grid::SetColumn(area, 1);
    auto header = Grid();
    header.Background(Brush(palette_.side));
    header.BorderThickness({0, 0, 0, 1});
    header.BorderBrush(Brush(palette_.edge));
    header.Padding({20, 0, 20, 0});
    header.ColumnDefinitions().Append(theme::Col(1));
    header.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    auto live = Stack(true, 9);
    live.VerticalAlignment(VerticalAlignment::Center);
    auto dot = shapes::Ellipse();
    dot.Width(8);
    dot.Height(8);
    dot.Fill(Brush(monitor_->Paused() ? palette_.disk : palette_.gpu));
    dot.VerticalAlignment(VerticalAlignment::Center);
    live.Children().Append(dot);
    time_ = Text(L"Başlatılıyor", 13, false, 600);
    time_.VerticalAlignment(VerticalAlignment::Center);
    live.Children().Append(time_);
    header.Children().Append(live);
    auto actions = Stack(true, 8);
    actions.VerticalAlignment(VerticalAlignment::Center);
    auto interval = ComboBox();
    interval.MinHeight(34);
    interval.FontSize(12);
    for (auto text : {L"250 ms", L"500 ms", L"1 saniye", L"2 saniye", L"5 saniye"}) interval.Items().Append(box_value(hstring(Localizer::T(text))));
    const int ms[] = {250, 500, 1000, 2000, 5000};
    int chosen = 2;
    for (int i = 0; i < 5; ++i) if (ms[i] == monitor_->Interval()) chosen = i;
    interval.SelectedIndex(chosen);
    interval.SelectionChanged([this](auto&& sender, auto&&) {
        auto selected = sender.template as<ComboBox>();
        const int options[] = {250, 500, 1000, 2000, 5000};
        int index = selected.SelectedIndex();
        if (index >= 0 && index < 5) monitor_->SetInterval(options[index]);
        SaveSettings();
    });
    if (!compact_) actions.Children().Append(interval);
    auto actionButton = [this](std::wstring_view title, std::wstring_view glyph, std::function<void()> action, bool primary = false) {
        auto b = Button(title, std::move(action), primary);
        auto p = Stack(true, 7);
        auto color = primary ? (dark_ ? theme::RGBc(7, 27, 35) : theme::RGBc(255, 255, 255)) : palette_.fg;
        p.Children().Append(Icon(glyph, color, 14));
        auto t = Text(title, 12, false, 550);
        t.Foreground(Brush(color));
        t.VerticalAlignment(VerticalAlignment::Center);
        p.Children().Append(t);
        b.Content(p);
        b.MinHeight(34);
        return b;
    };
    actions.Children().Append(actionButton(monitor_->Paused() ? L"Devam" : L"Duraklat", monitor_->Paused() ? L"\uE768" : L"\uE769",
                                           [this] { monitor_->SetPaused(!monitor_->Paused()); BuildShell(); }));
    if (!compact_) {
        actions.Children().Append(actionButton(dark_ ? L"Açık" : L"Koyu", dark_ ? L"\uE706" : L"\uE708",
                                               [this] { dark_ = !dark_; SaveSettings(); ApplyBackdrop(); BuildShell(); }));
        actions.Children().Append(actionButton(L"Mini", L"\uE92E", [this] { ToggleCompact(); }));
        actions.Children().Append(actionButton(L"Tepsi", L"\uE73F", [this] { Tray(true); }));
        actions.Children().Append(actionButton(L"Raporla", L"\uE896", [this] { Export(); }, true));
    } else {
        actions.Children().Append(actionButton(L"Büyüt", L"\uE740", [this] { ToggleCompact(); }, true));
    }
    Grid::SetColumn(actions, 1);
    header.Children().Append(actions);
    area.Children().Append(header);
    scroll_ = ScrollViewer();
    scroll_.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
    scroll_.HorizontalScrollBarVisibility(ScrollBarVisibility::Disabled);
    scroll_.SizeChanged([this](auto&&, auto&&) { UpdateOverviewLayout(); });
    Grid::SetRow(scroll_, 1);
    area.Children().Append(scroll_);
    auto footer = Border();
    footer.Background(Brush(palette_.side));
    footer.BorderThickness({0, 1, 0, 0});
    footer.BorderBrush(Brush(palette_.edge));
    footer.Padding({20, 5, 12, 5});
    status_ = Text(L"Windows sağlayıcıları başlatılıyor", 11, true);
    x::Automation::AutomationProperties::SetLiveSetting(status_, x::Automation::Peers::AutomationLiveSetting::Polite);
    footer.Child(status_);
    Grid::SetRow(footer, 2);
    area.Children().Append(footer);
    root_.Children().Append(area);
    window_.Content(root_);
    if (hwnd_) {
        BOOL dark = dark_;
        DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG,
                     reinterpret_cast<LPARAM>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_SHARED)));
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL,
                     reinterpret_cast<LPARAM>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_SHARED)));
    }
    BuildPage();
}

void Dashboard::Navigate(std::wstring page) {
    page_ = std::move(page);
    filter_.clear();
    pendingFilter_.clear();
    offset_ = 0;
    if (page_ != L"Olaylar") eventLevelFilter_ = L"Tümü";
    for (auto& [label, b] : navButtons_) {
        b.Background(Brush(label == page_ ? palette_.secondary : palette_.side));
        b.BorderBrush(Brush(label == page_ ? palette_.accent : palette_.side));
        b.BorderThickness({label == page_ ? 3.0 : 0.0, 0, 0, 0});
        if (navLabels_.contains(label)) navLabels_[label].Foreground(Brush(label == page_ ? palette_.accent : palette_.fg));
        if (navIcons_.contains(label)) navIcons_[label].Foreground(Brush(label == page_ ? palette_.accent : palette_.muted));
    }
    BuildPage();
}

void Dashboard::Header(std::wstring_view title, std::wstring_view subtitle) {
    auto heading = Stack(false, 3);
    heading.Children().Append(Text(title, 28, false, 700));
    if (!subtitle.empty()) heading.Children().Append(Text(subtitle, 14, true));
    body_.Children().Append(heading);
}

void Dashboard::BuildPage() {
    values_.clear();
    hardwareValues_.clear();
    secondaryValues_.clear();
    peakValues_.clear();
    utilizationMeters_.clear();
    coreMeters_.clear();
    coreGrid_ = nullptr;
    overviewExtra_ = nullptr;
    overviewPerformance_ = nullptr;
    overviewNetwork_ = nullptr;
    overviewNetworkHost_ = nullptr;
    overviewTelemetryExtra_ = nullptr;
    charts_.clear();
    table_ = nullptr;
    framePicker_ = nullptr;
    pagination_ = nullptr;
    searchBox_ = nullptr;
    processHeaderViews_.clear();
    performanceInventoryPtr_ = nullptr;
    performanceInventoryFilter_.clear();
    performanceInventoryBuilt_ = false;
    valuesTextCache_.clear();
    secondaryTextCache_.clear();
    peakTextCache_.clear();
    hardwareTextCache_.clear();
    meterValueCache_.clear();
    coreBarCache_.clear();
    coreTextCache_.clear();
    historyRevision_ = UINT64_MAX;
    diagnosticsSignature_ = SIZE_MAX;
    emptyStateShown_ = false;
    emptyStateCard_ = nullptr;
    emptyStateHost_ = nullptr;
    tablePool_.Reset(nullptr);
    body_ = Stack(false, 10);
    body_.Padding({22, 10, 22, 8});
    scroll_.Content(body_);
    if (page_ == L"Genel Bakış") BuildOverview();
    else if (page_ == L"CPU" || page_ == L"RAM" || page_ == L"GPU" || page_ == L"Depolama" || page_ == L"Ağ" || page_ == L"Sensörler") BuildPerformance();
    else if (page_ == L"İşlemler") BuildProcesses();
    else if (page_ == L"İşlem Ayrıntısı") BuildInspection();
    else if (page_ == L"Bağlantılar") BuildConnections();
    else if (page_ == L"Tanılama") BuildTrace();
    else if (page_ == L"Kare analizi") BuildFrames();
    else if (page_ == L"Alarmlar") BuildAlerts();
    else if (page_ == L"Geçmiş") BuildHistory();
    else if (page_ == L"Ayarlar") BuildSettings();
    else BuildInventory();
    UpdateOverviewLayout();
    serial_ = UINT64_MAX;
    Update(true);
}

void Dashboard::UpdateTable() {
    if (!table_ || !snap_) return;
    if (page_ == L"İşlemler" || page_ == L"Genel Bakış") {
        UpdateProcessTable();
    } else if (page_ == L"CPU" || page_ == L"RAM" || page_ == L"GPU" || page_ == L"Depolama" || page_ == L"Ağ" || page_ == L"Sensörler") {
        UpdatePerformanceTable();
    } else if (page_ == L"Bağlantılar") {
        UpdateConnectionsTable();
    } else if (page_ == L"İşlem Ayrıntısı") {
        UpdateInspectionTable();
    } else if (page_ == L"Alarmlar" || page_ == L"Kare analizi" || page_ == L"Tanılama") {
        UpdateDiagnosticsTable();
    } else {
        UpdateInventoryTable();
    }
}

void Dashboard::Update(bool force) {
    auto latest = monitor_->Latest();
    auto currentInventory = monitor_->Hardware();
    bool changed = currentInventory != inv_;
    inv_ = std::move(currentInventory);
    if (!latest) return;
    CheckAlerts(*latest);
    const auto clearResult = historyClearPending_ ? monitor_->HistoryClearResult() : std::optional<bool>{};
    if (clearResult.has_value()) {
        historyClearPending_ = false;
        if (page_ == L"Ayarlar") UpdateFileSizeText();
        if (hwnd_) MessageBoxW(hwnd_, Localizer::T(*clearResult ? L"SQLite geçmiş veritabanı temizlendi" : L"Geçmiş temizlenemedi").c_str(),
                              L"SysMonitor Ultimate", MB_OK | (*clearResult ? MB_ICONINFORMATION : MB_ICONWARNING));
    }
    if (hwnd_ && IsIconic(hwnd_) && !trayVisible_) {
        snap_ = latest;
        UpdateProcessMap();
        return;
    }
    if (trayVisible_) {
        snap_ = latest;
        UpdateProcessMap();
        UpdateTrayTooltip(*latest);
        return;
    }
    const size_t newIcons = DrainReadyIcons();
    if (!force && !changed && serial_ == latest->serial && historyRevision_ == latest->historyRevision) {
        if (newIcons && (page_ == L"İşlemler" || page_ == L"Genel Bakış")) UpdateTable();
        if (page_ == L"Kare analizi") SyncFrameTargets(*latest);
        if (page_ == L"Tanılama" || page_ == L"Kare analizi") UpdateTable();
        if (page_ == L"İşlem Ayrıntısı") {
            const auto detail = monitor_->Inspection();
            if (detail != lastInspection_) { UpdateTable(); lastInspection_ = detail; }
        }
        return;
    }
    const bool historyChanged = historyRevision_ != latest->historyRevision;
    serial_ = latest->serial;
    historyRevision_ = latest->historyRevision;
    snap_ = latest;
    UpdateProcessMap();
    UpdateMetricValues();
    if (page_ == L"Kare analizi") SyncFrameTargets(*latest);
    if (force || changed || historyChanged || latest->serial % 2 == 0) {
        const bool sparkTick = force || changed || historyChanged || latest->serial % 4 == 0;
        for (auto& chart : charts_) {
            if (!chart.spark || sparkTick) Draw(chart, *snap_);
        }
    }
    const bool realtime = page_ == L"Genel Bakış" || page_ == L"CPU" || page_ == L"RAM" || page_ == L"GPU" || page_ == L"Depolama" ||
                          page_ == L"Ağ" || page_ == L"Sensörler" || page_ == L"İşlemler" || page_ == L"Bağlantılar" ||
                          page_ == L"Alarmlar" || page_ == L"Tanılama" || page_ == L"Kare analizi";
    const auto detail = monitor_->Inspection();
    if (force || changed || realtime || newIcons || (page_ == L"İşlem Ayrıntısı" && detail != lastInspection_)) UpdateTable();
    lastInspection_ = detail;
    if (page_ == L"Ayarlar") UpdateFileSizeText();
    if (time_) time_.Text(hstring((monitor_->Paused() ? std::wstring(Localizer::T(L"Duraklatıldı")) : std::wstring(Localizer::T(L"Canlı"))) + L" · " + FormatTime()));
    if (status_)
        status_.Text(hstring(Localizer::T(L"Örnek ") + std::to_wstring(snap_->serial) + L"  ·  " + Localizer::T(L"Toplama") + L" " + FormatNumber(snap_->reportMs) + L" ms  ·  " +
                             std::to_wstring(snap_->processes ? snap_->processes->size() : 0) + L" " + Localizer::T(L"işlem") + L"  ·  " + Localizer::T(snap_->error) +
                             (inv_ && inv_->ready ? L"" : L"  ·  " + Localizer::T(L"Envanter okunuyor"))));
}

void Dashboard::LoadSettings() {
    settings_ = SettingsStore::Load(DataPath() / L"settings.json");
    dark_ = settings_.dark;
    monitor_->SetInterval(settings_.interval);
    monitor_->SetThreshold(L"CPU", settings_.cpuThreshold);
    monitor_->SetThreshold(L"RAM", settings_.ramThreshold);
    monitor_->SetThreshold(L"Disk", settings_.diskThreshold);
    compactTopmost_ = settings_.compactTopmost;
    Localizer::SetLanguage(settings_.language);
    normalX_ = settings_.x;
    normalY_ = settings_.y;
    normalWidth_ = settings_.width;
    normalHeight_ = settings_.height;
    maximized_ = settings_.maximized;
}

void Dashboard::HideEmptyState() {
    if (emptyStateShown_ && emptyStateHost_ && emptyStateCard_) {
        uint32_t index = 0;
        if (emptyStateHost_.Children().IndexOf(emptyStateCard_, index)) emptyStateHost_.Children().RemoveAt(index);
    }
    emptyStateShown_ = false;
    emptyStateCard_ = nullptr;
    emptyStateHost_ = nullptr;
}

void Dashboard::SetEmptyState(controls::StackPanel const& host, bool show, std::wstring_view message) {
    if (!host) return;
    if (!show) {
        HideEmptyState();
        return;
    }
    if (emptyStateShown_ && emptyStateHost_ == host) return;
    HideEmptyState();
    emptyStateHost_ = host;
    emptyStateCard_ = Card(Text(message, 14, true), 12);
    host.Children().Append(emptyStateCard_);
    emptyStateShown_ = true;
}

void Dashboard::SaveSettings() {
    settings_.dark = dark_;
    settings_.interval = monitor_->Interval();
    settings_.cpuThreshold = monitor_->Threshold(L"CPU");
    settings_.ramThreshold = monitor_->Threshold(L"RAM");
    settings_.diskThreshold = monitor_->Threshold(L"Disk");
    settings_.compactTopmost = compactTopmost_;
    settings_.language = Localizer::IsEnglish() ? L"en" : L"tr";
    settings_.x = normalX_;
    settings_.y = normalY_;
    settings_.width = normalWidth_;
    settings_.height = normalHeight_;
    settings_.maximized = maximized_;
    settings_.dpi = hwnd_ ? static_cast<int>(GetDpiForWindow(hwnd_)) : settings_.dpi;
    if (!SettingsStore::Save(DataPath() / L"settings.json", settings_) && status_)
        status_.Text(hstring(Localizer::T(L"Ayarlar kaydedilemedi") + L" · " + DataPath().wstring()));
}

void Dashboard::Export(std::wstring_view format) {
    if (!snap_ || !inv_) return;
    std::filesystem::path path;
    if ((format == L"CSV" || format == L"csv" ? ExportSnapshot(*snap_, *inv_, path) : ExportReport(*snap_, *inv_, format, path)) && status_)
        status_.Text(hstring(Localizer::T(L"Rapor yazıldı") + L" · " + path.wstring()));
    else if (status_)
        status_.Text(hstring(Localizer::T(L"Rapor yazılamadı")));
}

void Dashboard::ToggleCompact() {
    if (!compact_) {
        SaveWindowGeometry();
        compact_ = true;
        page_ = L"Genel Bakış";
        BuildShell();
        if (hwnd_) {
            SetWindowPos(hwnd_, nullptr, 0, 0, 500, 640, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
            ApplyCompactTopmost();
        }
    } else {
        compact_ = false;
        BuildShell();
        if (hwnd_) {
            const bool placed = normalX_ != INT_MIN && normalY_ != INT_MIN;
            UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
            if (!placed) flags |= SWP_NOMOVE;
            SetWindowPos(hwnd_, HWND_NOTOPMOST, placed ? normalX_ : 0, placed ? normalY_ : 0, normalWidth_, normalHeight_, flags);
            if (maximized_) ShowWindow(hwnd_, SW_SHOWMAXIMIZED);
        }
    }
}

void Dashboard::EnsureTrayIcon() {
    if (!hwnd_ || trayIconAdded_) return;
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = hwnd_;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    n.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_SHARED));
    if (!n.hIcon) n.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    n.uCallbackMessage = WM_APP + 101;
    wcscpy_s(n.szTip, L"SysMonitor Ultimate");
    if (Shell_NotifyIconW(NIM_ADD, &n)) trayIconAdded_ = true;
}

void Dashboard::RemoveTrayIcon() {
    if (!trayIconAdded_ || !hwnd_) return;
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = hwnd_;
    n.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &n);
    trayIconAdded_ = false;
}

void Dashboard::ShowTrayBalloon(std::wstring const& title, std::wstring const& text) {
    if (!hwnd_) return;
    EnsureTrayIcon();
    if (!trayIconAdded_) return;
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = hwnd_;
    n.uID = 1;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_WARNING;
    wcsncpy_s(n.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(n.szInfo, text.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

void Dashboard::CheckAlerts(const Snapshot& snapshot) {
    const auto& alerts = snapshot.alerts;
    if (!alertBaselineReady_) {
        alertBaselineReady_ = true;
        lastAlertCount_ = alerts.size();
        if (!alerts.empty()) {
            const auto& event = alerts.back();
            lastAlertSignature_ = event.metric + L"|" + event.status + L"|" + event.time;
        }
        return;
    }
    if (alerts.empty()) {
        lastAlertCount_ = 0;
        lastAlertSignature_.clear();
        return;
    }
    const auto& latest = alerts.back();
    const std::wstring signature = latest.metric + L"|" + latest.status + L"|" + latest.time;
    const bool fresh = alerts.size() > lastAlertCount_ ||
                       (alerts.size() == lastAlertCount_ && lastAlertCount_ >= 200 && signature != lastAlertSignature_);
    if (fresh && settings_.alertsNotify) {
        std::wstring body = Localizer::T(latest.metric) + L" · " + Localizer::T(latest.status) + L" · " + FormatMetric(latest.value, L"%") +
                            L" (" + Localizer::T(L"Eşik") + L" " + FormatMetric(latest.threshold, L"%") + L")";
        ShowTrayBalloon(Localizer::T(L"SysMonitor alarmı"), body);
    }
    lastAlertCount_ = alerts.size();
    lastAlertSignature_ = signature;
}

void Dashboard::Tray(bool hide) {
    if (!hwnd_) return;
    if (hide) {
        EnsureTrayIcon();
        if (trayIconAdded_) {
            trayVisible_ = true;
            if (timer_) timer_.Interval(std::chrono::milliseconds(1500));
            if (const auto latest = monitor_->Latest()) UpdateTrayTooltip(*latest);
            ShowWindow(hwnd_, SW_HIDE);
        }
    } else {
        RemoveTrayIcon();
        trayVisible_ = false;
        if (timer_) {
            timer_.Interval(std::chrono::milliseconds(400));
            timer_.Start();
        }
        ShowWindow(hwnd_, maximized_ ? SW_SHOWMAXIMIZED : SW_RESTORE);
        SetForegroundWindow(hwnd_);
        Update(true);
    }
}

void Dashboard::UpdateTrayTooltip(const Snapshot& snapshot) {
    if (!hwnd_) return;
    std::wstring tip = L"SysMonitor · CPU " + FormatNumber(snapshot.cpu.value_or(0), 0) + L"% · RAM " + FormatNumber(snapshot.ram.value_or(0), 0) + L"%";
    if (const auto gpu = MaxReadingValue(snapshot, L"GPU sıcaklığı", L"Sensörler")) {
        tip += L" · GPU " + FormatNumber(*gpu, 0) + L" °C";
    }
    if (tip.size() > 127) tip.resize(127);
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = hwnd_;
    n.uID = 1;
    n.uFlags = NIF_TIP;
    wcscpy_s(n.szTip, tip.c_str());
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

LRESULT CALLBACK Dashboard::Subclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    auto* self = reinterpret_cast<Dashboard*>(data);
    if (msg == WM_DPICHANGED && self) {
        const auto* suggested = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        self->BuildShell();
        return 0;
    }
    if (msg == WM_APP + 101 && self) {
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) self->Tray(false);
        if (lp == WM_RBUTTONUP) {
            auto menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, Localizer::T(L"Göster").c_str());
            AppendMenuW(menu, MF_STRING, 2, Localizer::T(L"Kapat").c_str());
            POINT at{};
            GetCursorPos(&at);
            SetForegroundWindow(hwnd);
            auto result = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, at.x, at.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            if (result == 1) self->Tray(false);
            if (result == 2) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    }
    if (msg == WM_KEYDOWN && self) {
        if (wp == VK_SPACE && (lp & (1 << 30))) return 0;
        self->HandleWindowKey(static_cast<unsigned>(wp));
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

} // namespace sysmon::ui
