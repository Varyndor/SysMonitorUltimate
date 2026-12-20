#pragma once
#include "../core/monitor.hpp"
#include "../core/trace.hpp"
#include "../windows/frames.hpp"
#include "chart_widget.hpp"
#include "localization.hpp"
#include "process_icons.hpp"
#include "settings_store.hpp"
#include "table_pool.hpp"
#include "theme.hpp"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace sysmon::ui {
using winrt::hstring;

class Dashboard {
public:
    explicit Dashboard(x::Window const& window);
    ~Dashboard();
    void Open();

private:
    x::Window window_{nullptr};
    std::shared_ptr<Monitor> monitor_;
    std::shared_ptr<TraceSession> trace_;
    std::shared_ptr<FrameCapture> frames_;
    bool compact_{false};
    HWND hwnd_{};
    uint32_t selectedPid_{};
    uint32_t frameTargetPid_{};
    uint64_t frameTargetCreated_{};
    std::wstring frameTargetName_;
    bool dark_{true};
    int seconds_{60};
    int overviewSeconds_{60};
    std::wstring selectedHistory_, selectedHistoryUnit_;
    Palette palette_;
    std::wstring page_ = L"Genel Bakış", filter_, sort_ = L"CPU";
    controls::StackPanel emptyStateHost_{nullptr};
    controls::Border emptyStateCard_{nullptr};
    bool emptyStateShown_{};
    bool settingsDirty_{};
    size_t diagnosticsSignature_{SIZE_MAX};
    std::vector<Process> currentFrameTargets_;
    controls::ComboBox framePicker_{nullptr};
    bool ascending_{false};
    size_t offset_{0};
    uint64_t serial_{UINT64_MAX};
    uint64_t historyRevision_{UINT64_MAX};
    bool historyClearPending_{};
    size_t lastAlertCount_{};
    std::wstring lastAlertSignature_;
    bool alertBaselineReady_{};
    bool trayIconAdded_{};
    int eventLimit_{60};
    std::wstring eventRangeFilter_ = L"Tüm zamanlar";
    std::shared_ptr<const Inventory> inv_;
    std::shared_ptr<const Snapshot> snap_;
    std::shared_ptr<const std::vector<Group>> lastInspection_;
    std::map<uint32_t, const Process*> processMap_;
    std::shared_ptr<const Snapshot> processMapOwner_;
    std::wstring eventLevelFilter_ = L"Tümü";
    AppSettings settings_;
    bool compactTopmost_{true};
    int normalX_{INT_MIN}, normalY_{INT_MIN}, normalWidth_{1460}, normalHeight_{920};
    bool maximized_{false};
    bool trayVisible_{false};
    bool backdropActive_{false};
    controls::Grid root_{nullptr}, coreGrid_{nullptr}, overviewExtra_{nullptr};
    controls::Canvas overviewPerformance_{nullptr}, overviewNetwork_{nullptr};
    controls::Grid overviewNetworkHost_{nullptr};
    controls::StackPanel overviewTelemetryExtra_{nullptr};
    size_t overviewProcessRows_{5};
    controls::StackPanel nav_{nullptr}, body_{nullptr}, table_{nullptr};
    controls::TextBlock status_{nullptr}, time_{nullptr}, pauseText_{nullptr}, pagination_{nullptr}, fileSizeText_{nullptr};
    controls::TextBox searchBox_{nullptr};
    controls::ScrollViewer scroll_{nullptr};
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer timer_{nullptr};
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer filterTimer_{nullptr};
    std::wstring pendingFilter_;
    std::map<std::wstring, controls::TextBlock> values_;
    std::map<std::wstring, controls::Button> navButtons_;
    std::map<std::wstring, controls::TextBlock> navLabels_, navIcons_, hardwareValues_;
    std::map<std::wstring, controls::TextBlock> secondaryValues_, peakValues_;
    std::map<std::wstring, controls::ProgressBar> utilizationMeters_;
    media::ImageSource brandImage_{nullptr};
    std::map<std::wstring, media::ImageSource> processIcons_;
    ProcessIconCache iconCache_{512};
    TablePool tablePool_;
    std::map<std::wstring, controls::TextBlock> processHeaderViews_;
    const Inventory* performanceInventoryPtr_{};
    std::wstring performanceInventoryFilter_;
    bool performanceInventoryBuilt_{};
    std::map<std::wstring, std::wstring> valuesTextCache_, secondaryTextCache_, peakTextCache_, hardwareTextCache_;
    std::map<std::wstring, double> meterValueCache_, coreBarCache_;
    std::map<std::wstring, std::wstring> coreTextCache_;
    std::map<std::wstring, std::pair<controls::ProgressBar, controls::TextBlock>> coreMeters_;
    std::vector<Chart> charts_;

    media::SolidColorBrush Brush(Color c) const;
    controls::TextBlock Text(std::wstring_view text, double size = 14, bool secondary = false, int weight = 400) const;
    controls::StackPanel Stack(bool horizontal = false, double spacing = 12) const;
    controls::Border Card(x::UIElement const& child, double padding = 16) const;
    controls::Button Button(std::wstring_view title, std::function<void()> action, bool accent = false);
    controls::TextBlock Icon(std::wstring_view glyph, Color color, double size = 17) const;

    void ApplyBackdrop();
    void RestoreNormalGeometry();
    void SaveWindowGeometry();
    void ApplyCompactTopmost();
    bool IsInteractiveFocus() const;
    void HandleWindowKey(unsigned key);
    void EnsureTrayIcon();
    void RemoveTrayIcon();
    void ShowTrayBalloon(std::wstring const& title, std::wstring const& text);
    void CheckAlerts(const Snapshot& snapshot);

    void BuildShell();
    void Navigate(std::wstring page);
    void BuildPage();
    void Header(std::wstring_view title, std::wstring_view subtitle = {});
    void Metrics(std::vector<std::tuple<std::wstring, std::wstring, Color>> const& definitions);
    controls::Border ChartCard(std::wstring_view label, std::vector<std::pair<std::wstring, Color>> series,
                               bool rate = false, double height = 220, bool timelineControls = false,
                               std::wstring_view unit = {});
    void AddChart(std::wstring_view label, std::vector<std::pair<std::wstring, Color>> series, bool rate = false,
                  double height = 220);
    void Draw(Chart& chart, const Snapshot& snapshot);
    Chart* FindChartByOverlay(controls::Canvas const& overlay);
    void UpdateChartHover(Chart& chart, double pointerX);
    void HideChartHover(Chart& chart);
    void ToggleSeries(Chart& chart, std::wstring const& key);
    void Update(bool force = false);
    void UpdateMetricValues();
    void UpdateTable();
    void UpdateProcessTable();
    void UpdatePerformanceTable();
    void UpdateConnectionsTable();
    void UpdateInventoryTable();
    void UpdateDiagnosticsTable();
    void SyncFrameTargets(const Snapshot& snapshot);
    void UpdateInspectionTable();
    void BuildOverview();
    void UpdateOverviewLayout();
    controls::Border MetricTile(const std::wstring& id, const std::wstring& label, Color color);
    void UpdateHardwareValues();
    void UpdateCoreGrid();
    media::ImageSource ProcessIcon(std::wstring_view path);
    size_t DrainReadyIcons();
    const Process* FindProcess(uint32_t pid) const;
    void UpdateProcessMap();
    void OpenInspection(uint32_t pid, uint64_t created);
    void CopyRowPayload(RowTag const& tag);
    void BuildProcessHeader(bool detailed);
    void UpdateProcessHeader();
    void BuildPerformance();
    void BuildProcesses();
    void BuildInventory();
    void BuildHistory();
    void BuildTrace();
    void BuildFrames();
    void BuildConnections();
    void BuildInspection();
    void BuildAlerts();
    void BuildSettings();
    void Tray(bool hide);
    void ToggleCompact();
    void UpdateTrayTooltip(const Snapshot& snapshot);
    void UpdateFileSizeText();
    void ClearHistoryDatabase();
    static LRESULT CALLBACK Subclass(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    void FilterControls(bool processMode);
    void AddFields(Group const& group);
    void SetValue(std::wstring_view key, std::wstring const& value);
    void SetEmptyState(controls::StackPanel const& host, bool show, std::wstring_view message);
    void HideEmptyState();
    void LoadSettings();
    void SaveSettings();
    void Export(std::wstring_view format = L"csv");
};
} // namespace sysmon::ui
