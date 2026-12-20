#include <winrt/Microsoft.UI.Xaml.Input.h>
#include "dashboard.hpp"
#include <algorithm>
#include <cmath>
#include <tuple>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;
namespace shapes = x::Shapes;

Border Dashboard::MetricTile(const std::wstring& id, const std::wstring& label, Color color) {
    auto panel = Stack(false, 4);
    const bool utilization = id == L"CPU" || id == L"RAM" || id == L"GPU" || id == L"Disk";
    const bool rate = id == L"İndirme" || id == L"Yükleme" || id == L"Okuma" || id == L"Yazma";
    const bool sparkVisible = utilization || (rate && !compact_);
    std::wstring glyph = id == L"CPU" ? L"\uE964"
                                    : id == L"RAM" || id.starts_with(L"RAM") ? L"\uE950"
                                    : id.starts_with(L"GPU") ? L"\uE7F4"
                                    : id == L"Disk" ? L"\uEDA2"
                                    : rate ? L"\uE968"
                                    : id.find(L"sıcaklık") != id.npos ? L"\uE9CA"
                                    : id.find(L"güç") != id.npos ? L"\uE945"
                                                                  : L"\uE9D9";
    auto titleRow = Grid();
    titleRow.ColumnDefinitions().Append(theme::Col(1));
    titleRow.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    auto caption = Text(label, 13, false, 600);
    caption.VerticalAlignment(VerticalAlignment::Center);
    titleRow.Children().Append(caption);
    Border icon;
    icon.Width(31);
    icon.Height(31);
    icon.CornerRadius({9, 9, 9, 9});
    icon.Background(Brush(Color{30, color.R, color.G, color.B}));
    icon.Child(Icon(glyph, color, 17));
    Grid::SetColumn(icon, 1);
    titleRow.Children().Append(icon);
    panel.Children().Append(titleRow);
    auto valueRow = Grid();
    valueRow.ColumnDefinitions().Append(theme::Col(1.4));
    if (sparkVisible) valueRow.ColumnDefinitions().Append(theme::Col(1));
    valueRow.ColumnSpacing(6);
    auto number = Text(L"—", utilization ? 30 : rate ? 23 : 26, false, 700);
    number.VerticalAlignment(VerticalAlignment::Center);
    valueRow.Children().Append(number);
    values_.emplace(id, number);
    if (sparkVisible) {
        Canvas spark;
        spark.Height(34);
        spark.HorizontalAlignment(HorizontalAlignment::Stretch);
        Grid::SetColumn(spark, 1);
        valueRow.Children().Append(spark);
        Chart chart;
        chart.canvas = spark;
        chart.series = {{id, color}};
        chart.rate = rate;
        chart.spark = true;
        chart.seconds = 60;
        charts_.push_back(std::move(chart));
        spark.SizeChanged([this](auto&& sender, auto&&) {
            auto canvas = sender.template as<Canvas>();
            if (!snap_) return;
            for (auto& chart : charts_) {
                if (chart.canvas == canvas) {
                    Draw(chart, *snap_);
                    break;
                }
            }
        });
    }
    panel.Children().Append(valueRow);
    if (utilization || rate) {
        auto sub = Text(L"Ölçüm hazırlanıyor", 11, true, 450);
        secondaryValues_.emplace(id, sub);
        panel.Children().Append(sub);
    }
    if (utilization) {
        ProgressBar meter;
        meter.Minimum(0);
        meter.Maximum(100);
        meter.Height(4);
        meter.Foreground(Brush(color));
        meter.Background(Brush(palette_.secondary));
        panel.Children().Append(meter);
        utilizationMeters_.emplace(id, meter);
        if (page_ == L"Genel Bakış" && !compact_) {
            auto peak = Text(Localizer::T(L"60 sn zirve") + L" · —", 10, true, 500);
            peakValues_.emplace(id, peak);
            panel.Children().Append(peak);
        }
    }
    auto card = Card(panel, 10);
    if (page_ == L"Genel Bakış" && utilization && !compact_) {
        auto target = id == L"Disk" ? L"Depolama" : id;
        card.Tapped([this, target](auto&&, auto&&) { Navigate(target); });
    }
    return card;
}

void Dashboard::Metrics(std::vector<std::tuple<std::wstring, std::wstring, Color>> const& definitions) {
    auto grid = Grid();
    grid.ColumnSpacing(10);
    grid.RowSpacing(10);
    size_t columns = compact_ ? std::min<size_t>(2, definitions.size()) : std::min<size_t>(definitions.size() == 9 ? 3 : 4, definitions.size());
    for (size_t i = 0; i < columns; ++i) grid.ColumnDefinitions().Append(theme::Col(1));
    for (size_t i = 0; i < (definitions.size() + columns - 1) / columns; ++i) grid.RowDefinitions().Append(theme::Row(1, GridUnitType::Auto));
    for (size_t i = 0; i < definitions.size(); ++i) {
        auto& [id, label, color] = definitions[i];
        auto card = MetricTile(id, label, color);
        Grid::SetColumn(card, static_cast<int>(i % columns));
        Grid::SetRow(card, static_cast<int>(i / columns));
        grid.Children().Append(card);
    }
    grid.SizeChanged([count = definitions.size()](auto&& sender, auto&&) {
        auto grid = sender.template as<Grid>();
        auto width = grid.ActualWidth();
        size_t desired = std::min(count, static_cast<size_t>(width >= 840 ? (count == 9 ? 3 : 4) : width >= 630 ? 3 : 2));
        if (!desired || grid.ColumnDefinitions().Size() == desired) return;
        grid.ColumnDefinitions().Clear();
        grid.RowDefinitions().Clear();
        for (size_t i = 0; i < desired; ++i) grid.ColumnDefinitions().Append(theme::Col(1));
        for (size_t i = 0; i < (count + desired - 1) / desired; ++i) grid.RowDefinitions().Append(theme::Row(1, GridUnitType::Auto));
        for (size_t i = 0; i < count; ++i) {
            auto child = grid.Children().GetAt(static_cast<uint32_t>(i)).template as<FrameworkElement>();
            Grid::SetColumn(child, static_cast<int>(i % desired));
            Grid::SetRow(child, static_cast<int>(i / desired));
        }
    });
    body_.Children().Append(grid);
}

void Dashboard::BuildOverview() {
    auto pageHead = Grid();
    pageHead.ColumnDefinitions().Append(theme::Col(1));
    pageHead.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    pageHead.ColumnSpacing(16);
    auto title = Stack(false, 2);
    title.Children().Append(Text(L"Sistem genel bakışı", 28, false, 700));
    auto summary = Text(L"Donanım bilgileri okunuyor", 13, true);
    hardwareValues_.emplace(L"summary", summary);
    title.Children().Append(summary);
    pageHead.Children().Append(title);
    auto stats = Stack(true, 15);
    stats.VerticalAlignment(VerticalAlignment::Center);
    auto stat = [&](const wchar_t* id, const wchar_t* label) {
        auto p = Stack(false, 2);
        p.Children().Append(Text(label, 11, true, 600));
        auto value = Text(L"—", 16, false, 700);
        values_.emplace(id, value);
        p.Children().Append(value);
        stats.Children().Append(p);
    };
    stat(L"Uptime", L"Çalışma süresi");
    if (!compact_) {
        stat(L"İşlem sayısı", L"İşlem sayısı");
        stat(L"Toplama süresi", L"Toplama süresi");
    }
    auto badge = Card(stats, 8);
    badge.VerticalAlignment(VerticalAlignment::Center);
    Grid::SetColumn(badge, 1);
    pageHead.Children().Append(badge);
    body_.Children().Append(pageHead);
    Metrics({{L"CPU", L"İşlemci", palette_.cpu}, {L"RAM", L"Bellek", palette_.ram}, {L"GPU", L"Ekran kartı", palette_.gpu}, {L"Disk", L"Depolama", palette_.disk}});
    if (compact_) {
        Metrics({{L"İndirme", L"İndirme", palette_.network}, {L"Yükleme", L"Yükleme", palette_.ram}});
        return;
    }
    auto split = [this](Border const& main, Border const& side) {
        Grid grid;
        grid.ColumnSpacing(12);
        grid.RowSpacing(12);
        grid.ColumnDefinitions().Append(theme::Col(1.65));
        grid.ColumnDefinitions().Append(theme::Col(1));
        grid.Children().Append(main);
        Grid::SetColumn(side, 1);
        grid.Children().Append(side);
        grid.SizeChanged([](auto&& sender, auto&&) {
            auto grid = sender.template as<Grid>();
            bool wide = grid.ActualWidth() >= 810;
            if (wide == (grid.ColumnDefinitions().Size() == 2)) return;
            grid.ColumnDefinitions().Clear();
            grid.RowDefinitions().Clear();
            grid.ColumnDefinitions().Append(theme::Col(wide ? 1.65 : 1));
            if (wide) grid.ColumnDefinitions().Append(theme::Col(1));
            else {
                grid.RowDefinitions().Append(theme::Row(1, GridUnitType::Auto));
                grid.RowDefinitions().Append(theme::Row(1, GridUnitType::Auto));
            }
            auto other = grid.Children().GetAt(1).as<FrameworkElement>();
            Grid::SetColumn(other, wide ? 1 : 0);
            Grid::SetRow(other, wide ? 0 : 1);
        });
        body_.Children().Append(grid);
        return grid;
    };
    auto performance = ChartCard(L"Kaynak performansı", {{L"CPU", palette_.cpu}, {L"RAM", palette_.ram}, {L"GPU", palette_.gpu}, {L"Disk", palette_.disk}}, false, 128, true);
    overviewPerformance_ = charts_.back().canvas;
    auto health = Stack(false, 6);
    auto healthHead = Grid();
    healthHead.ColumnDefinitions().Append(theme::Col(1));
    healthHead.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    healthHead.Children().Append(Text(L"Donanım telemetrisi", 17, false, 650));
    auto detail = Button(L"Sensörler  →", [this] { Navigate(L"Sensörler"); });
    detail.FontSize(12);
    detail.Padding({9, 4, 9, 4});
    Grid::SetColumn(detail, 1);
    healthHead.Children().Append(detail);
    health.Children().Append(healthHead);
    const std::tuple<const wchar_t*, const wchar_t*, Color> sensors[] = {{L"CPU sıcaklık", L"İşlemci", palette_.cpu}, {L"GPU sıcaklık", L"Grafik işlemcisi", palette_.gpu}, {L"GPU hotspot", L"GPU sıcak noktası", palette_.disk}, {L"NVMe sıcaklık", L"En sıcak NVMe", palette_.network}};
    for (const auto& [id, label, color] : sensors) {
        auto row = Grid();
        row.ColumnDefinitions().Append(theme::Col(1.2));
        row.ColumnDefinitions().Append(theme::Col(1));
        row.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
        row.ColumnSpacing(10);
        auto txt = Text(label, 12, true, 550);
        txt.VerticalAlignment(VerticalAlignment::Center);
        row.Children().Append(txt);
        ProgressBar meter;
        meter.Minimum(0);
        meter.Maximum(120);
        meter.Height(5);
        meter.VerticalAlignment(VerticalAlignment::Center);
        meter.Foreground(Brush(color));
        meter.Background(Brush(palette_.secondary));
        Grid::SetColumn(meter, 1);
        row.Children().Append(meter);
        utilizationMeters_.emplace(id, meter);
        auto val = Text(L"—", 13, false, 700);
        val.MinWidth(65);
        val.TextAlignment(TextAlignment::Right);
        val.Foreground(Brush(color));
        values_.emplace(id, val);
        Grid::SetColumn(val, 2);
        row.Children().Append(val);
        health.Children().Append(row);
    }
    auto power = Grid();
    power.ColumnDefinitions().Append(theme::Col(1));
    power.ColumnDefinitions().Append(theme::Col(1));
    power.ColumnSpacing(9);
    for (int i = 0; i < 2; ++i) {
        auto id = i ? L"GPU güç" : L"CPU güç";
        auto p = Stack(false, 2);
        p.Children().Append(Text(i ? L"GPU gücü" : L"CPU paket gücü", 11, true, 600));
        auto val = Text(L"—", 16, false, 650);
        values_.emplace(id, val);
        p.Children().Append(val);
        Border tile;
        tile.Padding({9, 5, 9, 5});
        tile.Background(Brush(palette_.secondary));
        tile.CornerRadius({8, 8, 8, 8});
        tile.Child(p);
        Grid::SetColumn(tile, i);
        power.Children().Append(tile);
    }
    health.Children().Append(power);
    auto healthRow = Stack(true, 7);
    healthRow.Children().Append(Icon(L"\uE73E", palette_.muted, 14));
    auto drives = Text(L"NVMe durumları okunuyor", 12, true);
    hardwareValues_.emplace(L"drives", drives);
    healthRow.Children().Append(drives);
    health.Children().Append(healthRow);
    overviewTelemetryExtra_ = Stack(false, 6);
    auto divider = Border();
    divider.Height(1);
    divider.Background(Brush(palette_.edge));
    overviewTelemetryExtra_.Children().Append(divider);
    auto clocks = Grid();
    clocks.ColumnDefinitions().Append(theme::Col(1));
    clocks.ColumnDefinitions().Append(theme::Col(1));
    clocks.RowDefinitions().Append(theme::Row(1, GridUnitType::Auto));
    clocks.RowDefinitions().Append(theme::Row(1, GridUnitType::Auto));
    clocks.RowSpacing(8);
    clocks.ColumnSpacing(8);
    const std::pair<const wchar_t*, const wchar_t*> telemetry[] = {{L"CPU zirve frekans", L"CPU etkin zirve frekansı"}, {L"GPU frekans", L"GPU frekansı"}, {L"CPU voltaj", L"CPU çekirdek voltajı"}, {L"GPU fan", L"GPU fan hızı"}};
    for (int i = 0; i < 4; ++i) {
        auto p = Stack(false, 3);
        p.Children().Append(Text(telemetry[i].second, 11, true, 600));
        auto v = Text(L"—", 17, false, 650);
        values_.emplace(telemetry[i].first, v);
        p.Children().Append(v);
        Border tile;
        tile.Padding({10, 6, 10, 6});
        tile.Background(Brush(palette_.secondary));
        tile.CornerRadius({8, 8, 8, 8});
        tile.Child(p);
        Grid::SetColumn(tile, i % 2);
        Grid::SetRow(tile, i / 2);
        clocks.Children().Append(tile);
    }
    overviewTelemetryExtra_.Children().Append(clocks);
    overviewTelemetryExtra_.Visibility(Visibility::Collapsed);
    health.Children().Append(overviewTelemetryExtra_);
    split(performance, Card(health, 12));

    auto processes = Stack(false, 6);
    auto procHead = Grid();
    procHead.ColumnDefinitions().Append(theme::Col(1));
    procHead.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    auto procTitle = Stack(false, 2);
    procTitle.Children().Append(Text(L"En yoğun işlemler", 17, false, 650));
    procTitle.Children().Append(Text(L"Anlık CPU kullanımına göre", 12, true));
    procHead.Children().Append(procTitle);
    auto more = Button(L"İşlemler  →", [this] { Navigate(L"İşlemler"); });
    more.FontSize(12);
    more.Padding({9, 4, 9, 4});
    Grid::SetColumn(more, 1);
    procHead.Children().Append(more);
    processes.Children().Append(procHead);
    table_ = Stack(false, 2);
    BuildProcessHeader(false);
    tablePool_.Reset(table_);
    processes.Children().Append(table_);
    auto net = Stack(false, 6);
    auto netHead = Grid();
    netHead.ColumnDefinitions().Append(theme::Col(1));
    netHead.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    netHead.Children().Append(Text(L"Ağ trafiği", 17, false, 650));
    auto netMore = Button(L"Ağ  →", [this] { Navigate(L"Ağ"); });
    netMore.FontSize(12);
    netMore.Padding({9, 4, 9, 4});
    Grid::SetColumn(netMore, 1);
    netHead.Children().Append(netMore);
    net.Children().Append(netHead);
    auto networkGrid = Grid();
    networkGrid.ColumnDefinitions().Append(theme::Col(1));
    networkGrid.ColumnDefinitions().Append(theme::Col(1));
    networkGrid.ColumnSpacing(12);
    for (int i = 0; i < 2; ++i) {
        auto id = i ? L"Yükleme" : L"İndirme";
        auto p = Stack(false, 2);
        auto label = Text(i ? L"↑ Yükleme" : L"↓ İndirme", 12, false, 600);
        label.Foreground(Brush(i ? palette_.ram : palette_.network));
        p.Children().Append(label);
        auto v = Text(L"—", 20, false, 700);
        values_.emplace(id, v);
        p.Children().Append(v);
        Grid::SetColumn(p, i);
        networkGrid.Children().Append(p);
    }
    net.Children().Append(networkGrid);
    Grid networkHost;
    networkHost.Height(88);
    networkHost.HorizontalAlignment(HorizontalAlignment::Stretch);
    Canvas networkAxes;
    networkAxes.HorizontalAlignment(HorizontalAlignment::Stretch);
    networkAxes.VerticalAlignment(VerticalAlignment::Stretch);
    networkHost.Children().Append(networkAxes);
    Canvas networkChart;
    networkChart.HorizontalAlignment(HorizontalAlignment::Stretch);
    networkChart.VerticalAlignment(VerticalAlignment::Stretch);
    networkHost.Children().Append(networkChart);
    net.Children().Append(networkHost);
    overviewNetwork_ = networkChart;
    overviewNetworkHost_ = networkHost;
    Chart network;
    network.axes = networkAxes;
    network.canvas = networkChart;
    network.series = {{L"İndirme", palette_.network}, {L"Yükleme", palette_.ram}};
    network.rate = true;
    network.seconds = overviewSeconds_;
    charts_.push_back(std::move(network));
    networkChart.SizeChanged([this](auto&& sender, auto&&) {
        auto canvas = sender.template as<Canvas>();
        if (!snap_) return;
        for (auto& chart : charts_) {
            if (chart.canvas == canvas) {
                Draw(chart, *snap_);
                break;
            }
        }
    });
    auto adapter = Text(L"Etkin ağ bağdaştırıcıları", 11, true);
    hardwareValues_.emplace(L"network", adapter);
    net.Children().Append(adapter);
    split(Card(processes, 12), Card(net, 12));

    auto cores = Stack(false, 8);
    auto coreHeader = Grid();
    coreHeader.ColumnDefinitions().Append(theme::Col(1));
    coreHeader.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    coreHeader.Children().Append(Text(L"Mantıksal işlemci yükü", 17, false, 650));
    auto cpuMore = Button(L"CPU  →", [this] { Navigate(L"CPU"); });
    cpuMore.FontSize(12);
    cpuMore.Padding({9, 4, 9, 4});
    Grid::SetColumn(cpuMore, 1);
    coreHeader.Children().Append(cpuMore);
    cores.Children().Append(coreHeader);
    coreGrid_ = Grid();
    coreGrid_.ColumnSpacing(8);
    coreGrid_.RowSpacing(8);
    cores.Children().Append(coreGrid_);
    auto memory = Stack(false, 8);
    auto memHeader = Grid();
    memHeader.ColumnDefinitions().Append(theme::Col(1));
    memHeader.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    memHeader.Children().Append(Text(L"Bellek dağılımı", 17, false, 650));
    auto ramMore = Button(L"RAM  →", [this] { Navigate(L"RAM"); });
    ramMore.FontSize(12);
    ramMore.Padding({9, 4, 9, 4});
    Grid::SetColumn(ramMore, 1);
    memHeader.Children().Append(ramMore);
    memory.Children().Append(memHeader);
    auto memValue = Text(L"—", 22, false, 700);
    values_.emplace(L"RAM kullanılan", memValue);
    memory.Children().Append(memValue);
    ProgressBar memoryMeter;
    memoryMeter.Minimum(0);
    memoryMeter.Maximum(100);
    memoryMeter.Height(7);
    memoryMeter.Foreground(Brush(palette_.ram));
    memoryMeter.Background(Brush(palette_.secondary));
    memory.Children().Append(memoryMeter);
    utilizationMeters_.emplace(L"Bellek dağılımı", memoryMeter);
    auto memFields = Grid();
    memFields.ColumnDefinitions().Append(theme::Col(1));
    memFields.ColumnDefinitions().Append(theme::Col(1));
    memFields.ColumnDefinitions().Append(theme::Col(1));
    memFields.ColumnSpacing(8);
    const std::pair<const wchar_t*, const wchar_t*> memoryItems[] = {{L"RAM uygun", L"Kullanılabilir"}, {L"Commit", L"Commit"}, {L"Önbellek", L"Önbellek"}};
    for (int i = 0; i < 3; ++i) {
        auto p = Stack(false, 3);
        p.Children().Append(Text(memoryItems[i].second, 11, true));
        auto v = Text(L"—", 16, false, 650);
        values_.emplace(memoryItems[i].first, v);
        p.Children().Append(v);
        Grid::SetColumn(p, i);
        memFields.Children().Append(p);
    }
    memory.Children().Append(memFields);
    overviewExtra_ = split(Card(cores, 12), Card(memory, 12));
    overviewExtra_.Visibility(Visibility::Collapsed);
}

void Dashboard::UpdateOverviewLayout() {
    if (page_ != L"Genel Bakış" || compact_ || !scroll_ || !overviewPerformance_ || !overviewNetwork_) return;
    const double height = scroll_.ActualHeight();
    if (height < 1) return;
    const bool expanded = height >= 1000;
    const double room = std::max(0.0, height - 820.0);
    const double chartHeight = expanded ? 132 + std::min(96.0, room * 0.28) : 128;
    const double networkHeight = expanded ? 92 + std::min(64.0, room * 0.18) : 88;
    if (std::abs(overviewPerformance_.Height() - chartHeight) > 2) overviewPerformance_.Height(chartHeight);
    if (overviewNetworkHost_ && std::abs(overviewNetworkHost_.Height() - networkHeight) > 2) overviewNetworkHost_.Height(networkHeight);
    if (overviewExtra_) overviewExtra_.Visibility(expanded ? Visibility::Visible : Visibility::Collapsed);
    if (overviewTelemetryExtra_) overviewTelemetryExtra_.Visibility(expanded ? Visibility::Visible : Visibility::Collapsed);
    if (overviewPerformance_) {
        for (auto& chart : charts_) {
            if (chart.canvas == overviewPerformance_) {
                chart.seconds = overviewSeconds_;
                break;
            }
        }
    }
    size_t count = expanded ? std::clamp<size_t>(5 + static_cast<size_t>(room / 110), 5, 10) : 5;
    if (count != overviewProcessRows_) {
        overviewProcessRows_ = count;
        if (table_ && snap_) UpdateTable();
    }
}

void Dashboard::SetValue(std::wstring_view key, std::wstring const& value) {
    auto f = values_.find(std::wstring(key));
    if (f != values_.end()) f->second.Text(hstring(value));
}

void Dashboard::UpdateMetricValues() {
    if (!snap_) return;
    for (auto& [name, view] : values_) theme::SetCachedText(view, valuesTextCache_, name, theme::MetricText(*snap_, name));
    for (auto& [name, meter] : utilizationMeters_) {
        Number value;
        if (name == L"CPU") value = snap_->cpu;
        else if (name == L"RAM" || name == L"Bellek dağılımı") value = snap_->ram;
        else if (name == L"GPU") value = snap_->gpu;
        else if (name == L"Disk") value = snap_->disk;
        else if (name == L"CPU sıcaklık") value = MaxReadingValue(*snap_, L"CPU sıcaklığı", L"Sensörler");
        else if (name == L"GPU sıcaklık") value = MaxReadingValue(*snap_, L"GPU sıcaklığı", L"Sensörler");
        else if (name == L"GPU hotspot") value = MaxReadingValue(*snap_, L"GPU hotspot", L"Sensörler");
        else if (name == L"NVMe sıcaklık")
            for (auto& r : snap_->readings)
                if (r.entity == L"Sensörler" && r.label.find(L"NVMe SMART") != r.label.npos && r.unit == L"°C" && r.value && (!value || *r.value > *value))
                    value = r.value;
        const double clamped = std::clamp(value.value_or(0), meter.Minimum(), meter.Maximum());
        const auto cached = meterValueCache_.find(name);
        if (cached == meterValueCache_.end() || std::abs(cached->second - clamped) > 0.005) {
            meter.Value(clamped);
            meterValueCache_[name] = clamped;
        }
    }
    for (auto& [name, view] : peakValues_) {
        Number peak;
        auto it = snap_->history.find(name);
        if (it != snap_->history.end())
            for (const auto& point : it->second)
                if (point.time >= snap_->time - 60 && point.value && (!peak || *point.value > *peak)) peak = point.value;
        theme::SetCachedText(view, peakTextCache_, name, Localizer::T(L"60 sn zirve") + L" · " + FormatMetric(peak, L"%"));
    }
    for (auto& [name, view] : secondaryValues_) {
        std::wstring text;
        if (name == L"CPU") {
            auto cpu = theme::FieldValue(inv_.get(), L"Donanım", L"İşlemci", L"Name");
            auto threads = theme::FieldValue(inv_.get(), L"Donanım", L"İşlemci", L"NumberOfLogicalProcessors");
            text = cpu.empty() ? Localizer::T(L"İşlemci bilgileri okunuyor") : cpu;
            const auto suffix = text.find(L" Processor");
            if (suffix != text.npos) text.resize(suffix);
            if (!threads.empty()) text += L" · " + threads + L" " + Localizer::T(L"mantıksal işlemci");
        } else if (name == L"RAM") {
            text = snap_->ramTotal ? FormatBytes(static_cast<double>(snap_->ramTotal - snap_->ramAvailable)) + L" / " + FormatBytes(static_cast<double>(snap_->ramTotal)) : Localizer::T(L"Bellek bilgisi okunuyor");
        } else if (name == L"GPU") {
            auto total = MaxReadingValue(*snap_, L"VRAM kapasitesi", L"GPU"), used = MaxReadingValue(*snap_, L"VRAM kullanımı", L"GPU");
            text = total ? FormatBytes(used.value_or(0)) + L" / " + FormatBytes(*total) + L" VRAM" : Localizer::T(L"Fiziksel GPU motorları");
            if (total && !used) text = L"— / " + FormatBytes(*total) + L" VRAM";
        } else if (name == L"Disk") {
            text = L"↓ " + FormatRate(snap_->read) + L" · ↑ " + FormatRate(snap_->write);
        } else if (name == L"İndirme" || name == L"Yükleme") {
            text = Localizer::T(L"Etkin fiziksel bağdaştırıcılar");
        } else {
            text = Localizer::T(L"Fiziksel disk aktarımı");
        }
        theme::SetCachedText(view, secondaryTextCache_, name, text);
    }
    UpdateHardwareValues();
    UpdateCoreGrid();
}

void Dashboard::UpdateCoreGrid() {
    if (!coreGrid_ || !snap_ || (page_ == L"Genel Bakış" && overviewExtra_ && overviewExtra_.Visibility() == Visibility::Collapsed)) return;
    std::vector<const Reading*> readings;
    for (const auto& reading : snap_->readings)
        if (reading.entity == L"CPU" && reading.label.starts_with(L"Mantıksal işlemci ")) readings.push_back(&reading);
    if (readings.empty()) return;
    std::ranges::sort(readings, [](auto a, auto b) { return a->label.size() != b->label.size() ? a->label.size() < b->label.size() : a->label < b->label; });
    if (coreMeters_.size() != readings.size()) {
        coreMeters_.clear();
        coreBarCache_.clear();
        coreTextCache_.clear();
        coreGrid_.Children().Clear();
        coreGrid_.ColumnDefinitions().Clear();
        coreGrid_.RowDefinitions().Clear();
        size_t columns = std::min<size_t>(6, readings.size());
        for (size_t n = 0; n < columns; ++n) coreGrid_.ColumnDefinitions().Append(theme::Col(1));
        for (size_t n = 0; n < (readings.size() + columns - 1) / columns; ++n) coreGrid_.RowDefinitions().Append(theme::Row(1, GridUnitType::Auto));
        for (size_t i = 0; i < readings.size(); ++i) {
            auto& label = readings[i]->label;
            auto panel = Stack(false, 5);
            auto row = Grid();
            row.ColumnDefinitions().Append(theme::Col(1));
            row.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
            row.Children().Append(Text(label, 11, true));
            auto value = Text(L"—", 13, false, 650);
            value.Foreground(Brush(palette_.cpu));
            Grid::SetColumn(value, 1);
            row.Children().Append(value);
            panel.Children().Append(row);
            ProgressBar bar;
            bar.Minimum(0);
            bar.Maximum(100);
            bar.Value(0);
            bar.Foreground(Brush(palette_.cpu));
            bar.Background(Brush(palette_.edge));
            panel.Children().Append(bar);
            Border border;
            border.Background(Brush(palette_.secondary));
            border.CornerRadius({8, 8, 8, 8});
            border.Padding({9, 8, 9, 8});
            border.Child(panel);
            Grid::SetColumn(border, static_cast<int>(i % columns));
            Grid::SetRow(border, static_cast<int>(i / columns));
            coreGrid_.Children().Append(border);
            coreMeters_.emplace(label, std::pair(bar, value));
        }
    }
    for (auto* reading : readings) {
        auto it = coreMeters_.find(reading->label);
        if (it == coreMeters_.end()) continue;
        const double value = reading->value.value_or(0);
        const auto cached = coreBarCache_.find(reading->label);
        if (cached == coreBarCache_.end() || std::abs(cached->second - value) > 0.05) {
            it->second.first.Value(value);
            coreBarCache_[reading->label] = value;
        }
        theme::SetCachedText(it->second.second, coreTextCache_, reading->label, FormatMetric(reading->value, L"%"));
    }
}

void Dashboard::UpdateHardwareValues() {
    if (hardwareValues_.contains(L"summary")) {
        auto pc = theme::FieldValue(inv_.get(), L"Donanım", L"İşlemci", L"Name"), gpu = theme::FieldValue(inv_.get(), L"Donanım", L"Ekran kartı", L"Name");
        auto os = theme::FieldValue(inv_.get(), L"Windows", L"İşletim sistemi", L"Caption");
        auto suffix = pc.find(L" Processor");
        if (suffix != pc.npos) pc.resize(suffix);
        std::wstring msg;
        if (!pc.empty()) msg = pc;
        if (!gpu.empty()) {
            if (!msg.empty()) msg += L"  ·  ";
            msg += gpu;
        }
        if (!os.empty()) {
            if (!msg.empty()) msg += L"  ·  ";
            msg += os;
        }
        theme::SetCachedText(hardwareValues_[L"summary"], hardwareTextCache_, L"summary",
                             msg.empty() ? Localizer::T(L"Donanım bilgileri okunuyor") : msg);
    }
    if (hardwareValues_.contains(L"network")) {
        std::wstring adapter = Localizer::T(L"Etkin bağdaştırıcılar · toplam trafik");
        if (snap_ && !snap_->primaryNetwork.empty()) adapter = snap_->primaryNetwork + L" · " + FormatMetric(snap_->primaryNetworkMbps, L"Mbps");
        theme::SetCachedText(hardwareValues_[L"network"], hardwareTextCache_, L"network", adapter);
    }
    if (hardwareValues_.contains(L"drives")) {
        size_t detected = 0, warnings = 0;
        bool unknown = false;
        if (inv_) {
            auto page = inv_->pages.find(L"Depolama");
            if (page != inv_->pages.end())
                for (auto& group : page->second)
                    if (group.name.starts_with(L"NVMe SMART")) {
                        ++detected;
                        bool seen = false;
                        for (auto& [key, value] : group.fields)
                            if (key == L"Kritik uyarı biti") {
                                seen = true;
                                if (value != L"0") ++warnings;
                            }
                        unknown |= !seen;
                    }
        }
        std::wstring message;
        if (Localizer::IsEnglish()) {
            message = detected ? std::to_wstring(detected) + L" NVMe · " +
                                       (unknown ? L"status missing"
                                                : warnings ? std::to_wstring(warnings) + L" SMART warning"
                                                           : L"no critical SMART warnings")
                               : L"Waiting for NVMe health data";
        } else {
            message = detected ? std::to_wstring(detected) + L" NVMe · " +
                                       (unknown ? L"durum eksik"
                                                : warnings ? std::to_wstring(warnings) + L" SMART uyarısı"
                                                           : L"kritik SMART uyarısı yok")
                               : L"NVMe sağlık verisi bekleniyor";
        }
        theme::SetCachedText(hardwareValues_[L"drives"], hardwareTextCache_, L"drives", message);
    }
}

} // namespace sysmon::ui
