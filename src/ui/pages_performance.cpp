#include "dashboard.hpp"
#include <algorithm>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;

void Dashboard::BuildPerformance() {
    if (page_ == L"CPU") {
        Header(L"İşlemci", L"Çekirdekler, iş parçacıkları, frekans ve performans sayaçları");
        Metrics({{L"CPU", L"Toplam CPU kullanımı", palette_.cpu}, {L"CPU sıcaklık", L"Paket sıcaklığı", palette_.disk}, {L"CPU güç", L"Paket gücü (PPT)", palette_.gpu}, {L"Uptime", L"Çalışma süresi", palette_.accent}});
        AddChart(L"İşlemci kullanımı", {{L"CPU", palette_.cpu}}, false, 195);
        auto view = Stack(false, 10);
        view.Children().Append(Text(L"Mantıksal işlemciler", 17, false, 650));
        coreGrid_ = Grid();
        coreGrid_.ColumnSpacing(9);
        coreGrid_.RowSpacing(9);
        view.Children().Append(coreGrid_);
        body_.Children().Append(Card(view, 15));
    } else if (page_ == L"RAM") {
        Header(L"Bellek", L"Fiziksel bellek, commit, önbellek ve çekirdek bellek kullanımı");
        Metrics({{L"RAM", L"RAM kullanım oranı", palette_.ram}, {L"RAM toplam", L"Toplam kapasite", palette_.ram}, {L"RAM kullanılan", L"Kullanılan", palette_.ram}, {L"RAM uygun", L"Kullanılabilir", palette_.accent}, {L"Commit", L"Kullanılan commit", palette_.ram}, {L"Commit limit", L"Commit sınırı", palette_.ram}, {L"Önbellek", L"Sistem önbelleği", palette_.ram}, {L"Kernel paged", L"Sayfalanmış çekirdek", palette_.ram}, {L"Kernel nonpaged", L"Sayfalanmamış çekirdek", palette_.ram}});
        AddChart(L"Bellek kullanımı", {{L"RAM", palette_.ram}}, false, 240);
    } else if (page_ == L"GPU") {
        Header(L"Grafik işlemcisi", L"DXGI adaptörleri, fiziksel GPU motorları, VRAM");
        Metrics({{L"GPU", L"En yoğun motor", palette_.gpu}, {L"GPU sıcaklık", L"GPU sıcaklığı", palette_.disk}, {L"GPU hotspot", L"GPU sıcak noktası", palette_.disk}, {L"GPU güç", L"GPU gücü", palette_.ram}});
        AddChart(L"GPU kullanımı", {{L"GPU", palette_.gpu}}, false, 240);
    } else if (page_ == L"Depolama") {
        Header(L"Depolama", L"Fiziksel disk başına etkinlik, IOPS, gecikme ve sağlık");
        Metrics({{L"Disk", L"En yoğun disk", palette_.disk}, {L"Okuma", L"Toplam okuma", palette_.network}, {L"Yazma", L"Toplam yazma", palette_.disk}});
        AddChart(L"Disk etkinliği", {{L"Disk", palette_.disk}}, false, 190);
        AddChart(L"Disk aktarımı", {{L"Okuma", palette_.network}, {L"Yazma", palette_.disk}}, true, 210);
    } else if (page_ == L"Ağ") {
        Header(L"Ağ", L"Bağdaştırıcı başına trafik, paketler ve bağlantı kapasitesi");
        Metrics({{L"İndirme", L"İndirme hızı", palette_.network}, {L"Yükleme", L"Yükleme hızı", palette_.ram}});
        AddChart(L"Çift yönlü trafik", {{L"İndirme", palette_.network}, {L"Yükleme", palette_.ram}}, true, 260);
    } else {
        Header(L"Sensörler", L"AMD ADLX ve desteklenen yerel performans sensörleri");
    }
    FilterControls(false);
    table_ = Stack(false, 2);
    if (page_ == L"Sensörler") {
        Grid header;
        header.ColumnDefinitions().Append(theme::Col(3.5));
        for (auto w : {1.0, 1.0, 1.0, 1.0, 1.7}) header.ColumnDefinitions().Append(theme::Col(w));
        header.ColumnSpacing(10);
        const wchar_t* labels[] = {L"Sensör", L"Anlık", L"Minimum", L"Maksimum", L"Ortalama", L"Kaynak"};
        for (int i = 0; i < 6; ++i) {
            auto t = Text(labels[i], 11, true, 650);
            t.VerticalAlignment(VerticalAlignment::Center);
            if (i >= 1 && i <= 4) t.TextAlignment(TextAlignment::Right);
            Grid::SetColumn(t, i);
            header.Children().Append(t);
        }
        Border border;
        border.Child(header);
        border.Background(Brush(palette_.secondary));
        border.CornerRadius({6, 6, 6, 6});
        border.Padding({8, 6, 8, 6});
        table_.Children().Append(border);
    } else {
        Grid header;
        header.ColumnDefinitions().Append(theme::Col(3));
        header.ColumnDefinitions().Append(theme::Col(1));
        header.ColumnDefinitions().Append(theme::Col(1));
        header.ColumnSpacing(8);
        auto title = Text(L"Metrik", 11, true, 650);
        title.VerticalAlignment(VerticalAlignment::Center);
        header.Children().Append(title);
        auto value = Text(L"Değer", 11, true, 650);
        value.VerticalAlignment(VerticalAlignment::Center);
        value.TextAlignment(TextAlignment::Right);
        Grid::SetColumn(value, 1);
        header.Children().Append(value);
        auto source = Text(L"Kaynak", 11, true, 650);
        source.VerticalAlignment(VerticalAlignment::Center);
        Grid::SetColumn(source, 2);
        header.Children().Append(source);
        Border border;
        border.Child(header);
        border.Background(Brush(palette_.secondary));
        border.CornerRadius({6, 6, 6, 6});
        border.Padding({8, 6, 8, 6});
        table_.Children().Append(border);
    }
    tablePool_.Reset(table_);
    body_.Children().Append(Card(table_, 10));
}

void Dashboard::UpdatePerformanceTable() {
    if (!snap_ || !tablePool_.Ready()) return;
    const theme::FilterQuery query{filter_};
    size_t visible = 0;
    if (page_ == L"Sensörler") {
        for (auto& reading : snap_->readings) {
            if (reading.entity != L"Sensörler") continue;
            if (!query.Matches(reading.label) && !query.Matches(reading.source)) continue;
            auto& slot = tablePool_.Slot(visible);
            if (!slot.built) {
                slot.built = true;
                slot.grid.ColumnDefinitions().Clear();
                slot.grid.ColumnDefinitions().Append(theme::Col(3.5));
                for (auto w : {1.0, 1.0, 1.0, 1.0, 1.7}) slot.grid.ColumnDefinitions().Append(theme::Col(w));
                slot.grid.ColumnSpacing(10);
                slot.cells.resize(6);
                for (int i = 0; i < 6; ++i) {
                    auto t = Text(L"", 12, false, i == 1 ? 650 : 400);
                    t.VerticalAlignment(VerticalAlignment::Center);
                    if (i == 5) t.Foreground(Brush(palette_.muted));
                    if (i == 1) t.Foreground(Brush(palette_.gpu));
                    if (i >= 1 && i <= 4) t.TextAlignment(TextAlignment::Right);
                    Grid::SetColumn(t, i);
                    slot.grid.Children().Append(t);
                    slot.cells[i].view = t;
                }
                slot.border.Padding({8, 4, 8, 4});
                slot.border.CornerRadius({6, 6, 6, 6});
            }
            const int parity = static_cast<int>(visible % 2);
            if (slot.parity != parity) {
                slot.parity = parity;
                slot.border.Background(parity ? Brush(Color{dark_ ? uint8_t(50) : uint8_t(95), palette_.secondary.R, palette_.secondary.G, palette_.secondary.B})
                                              : Brush(Color{0, 0, 0, 0}));
            }
            std::wstring low = L"—", high = L"—", avg = L"—";
            auto it = snap_->sensorStats.find(reading.label);
            if (it != snap_->sensorStats.end() && it->second.count) {
                auto& v = it->second;
                low = FormatMetric(v.minimum, reading.unit);
                high = FormatMetric(v.maximum, reading.unit);
                avg = FormatMetric(v.sum / static_cast<double>(v.count), reading.unit);
            }
            TablePool::SetCellText(slot.cells[0], reading.label);
            TablePool::SetCellText(slot.cells[1], FormatMetric(reading.value, reading.unit));
            TablePool::SetCellText(slot.cells[2], low);
            TablePool::SetCellText(slot.cells[3], high);
            TablePool::SetCellText(slot.cells[4], avg);
            TablePool::SetCellText(slot.cells[5], reading.source);
            ++visible;
        }
        tablePool_.ShowOnly(visible);
        SetEmptyState(table_, visible == 0 && filter_.empty(), L"Bu sağlayıcı erişilebilir veri bildirmedi");
        return;
    }
    const std::wstring group = page_ == L"Depolama" ? L"Disk" : page_;
    for (const auto& reading : snap_->readings) {
        if (reading.entity != group) continue;
        if (!query.Matches(reading.label) && !query.Matches(reading.source)) continue;
        auto& slot = tablePool_.Slot(visible);
        if (!slot.built) {
            slot.built = true;
            slot.grid.ColumnDefinitions().Clear();
            slot.grid.ColumnDefinitions().Append(theme::Col(3));
            slot.grid.ColumnDefinitions().Append(theme::Col(1));
            slot.grid.ColumnDefinitions().Append(theme::Col(1));
            slot.grid.ColumnSpacing(8);
            slot.cells.resize(3);
            auto label = Text(L"", 13);
            label.VerticalAlignment(VerticalAlignment::Center);
            Grid::SetColumn(label, 0);
            slot.grid.Children().Append(label);
            slot.cells[0].view = label;
            auto value = Text(L"", 13, false, 600);
            value.VerticalAlignment(VerticalAlignment::Center);
            value.TextAlignment(TextAlignment::Right);
            Grid::SetColumn(value, 1);
            slot.grid.Children().Append(value);
            slot.cells[1].view = value;
            auto source = Text(L"", 11, true);
            source.VerticalAlignment(VerticalAlignment::Center);
            Grid::SetColumn(source, 2);
            slot.grid.Children().Append(source);
            slot.cells[2].view = source;
            slot.border.Padding({6, 4, 6, 4});
            slot.border.CornerRadius({6, 6, 6, 6});
        }
        const int parity = static_cast<int>(visible % 2);
        if (slot.parity != parity) {
            slot.parity = parity;
            slot.border.Background(parity ? Brush(Color{dark_ ? uint8_t(50) : uint8_t(95), palette_.secondary.R, palette_.secondary.G, palette_.secondary.B})
                                          : Brush(Color{0, 0, 0, 0}));
        }
        TablePool::SetCellText(slot.cells[0], reading.label);
        TablePool::SetCellText(slot.cells[1], FormatMetric(reading.value, reading.unit));
        TablePool::SetCellText(slot.cells[2], reading.source);
        ++visible;
    }
    tablePool_.ShowOnly(visible);
    SetEmptyState(table_, visible == 0 && filter_.empty() && !(page_ == L"Depolama" || page_ == L"Ağ"), L"Bu sağlayıcı erişilebilir veri bildirmedi");
    if (page_ == L"Depolama" || page_ == L"Ağ") {
        if (inv_ && inv_->ready) {
            if (!performanceInventoryBuilt_ || performanceInventoryPtr_ != inv_.get() || performanceInventoryFilter_ != filter_) {
                tablePool_.ClearExtras();
                auto it = inv_->pages.find(page_);
                if (it != inv_->pages.end()) {
                    for (auto& groupItem : it->second)
                        if (query.Matches(groupItem.name)) AddFields(groupItem);
                }
                performanceInventoryBuilt_ = true;
                performanceInventoryPtr_ = inv_.get();
                performanceInventoryFilter_ = filter_;
            }
        }
    }
}

} // namespace sysmon::ui
