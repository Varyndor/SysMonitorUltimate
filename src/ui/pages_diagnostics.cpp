#include "dashboard.hpp"
#include "../core/history.hpp"
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <filesystem>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;

void Dashboard::BuildAlerts() {
    Header(L"Alarmlar", L"10 saniye sürekli eşik aşımı; 5 puanlık toparlanma histerezisi");
    auto settings = Stack(false, 8);
    for (auto name : {L"CPU", L"RAM", L"Disk"}) {
        auto row = Stack(true, 10);
        row.Children().Append(Text(name, 14, false, 600));
        NumberBox value;
        value.Minimum(5);
        value.Maximum(100);
        value.Value(monitor_.Threshold(name));
        value.SmallChange(5);
        value.Width(120);
        value.ValueChanged([this, key = std::wstring(name)](auto&& e, auto&&) {
            monitor_.SetThreshold(key, e.Value());
            SaveSettings();
        });
        row.Children().Append(value);
        settings.Children().Append(row);
    }
    body_.Children().Append(Card(settings, 14));
    table_ = Stack(false, 6);
    body_.Children().Append(table_);
}

void Dashboard::BuildHistory() {
    Header(L"Geçmiş", L"SQLite · 24 saat ham veri · 30 gün dakikalık özet · 365 gün saatlik özet");
    auto row = Stack(true);
    for (int seconds : {30, 60, 300, 900, 3600, 86400, 604800, 2592000, 31536000}) {
        std::wstring label;
        if (Localizer::Language() == L"en") {
            if (seconds == 31536000) label = L"1 year";
            else if (seconds < 60) label = std::to_wstring(seconds) + L" s";
            else if (seconds < 3600) label = std::to_wstring(seconds / 60) + L" min";
            else if (seconds < 86400) label = std::to_wstring(seconds / 3600) + L" h";
            else {
                const long long days = seconds / 86400;
                label = std::to_wstring(days) + (days == 1 ? L" day" : L" days");
            }
        } else {
            label = seconds == 31536000 ? L"1 yıl"
                                        : seconds < 60      ? L"30 sn"
                                        : seconds >= 86400  ? std::to_wstring(seconds / 86400) + L" gün"
                                        : seconds >= 3600   ? std::to_wstring(seconds / 3600) + L" saat"
                                        : seconds >= 60     ? std::to_wstring(seconds / 60) + L" dakika"
                                                            : std::to_wstring(seconds) + L" saniye";
        }
        row.Children().Append(Button(label,
                                     [this, seconds] {
                                         seconds_ = seconds;
                                         monitor_.SetHistoryWindow(seconds);
                                         BuildPage();
                                     },
                                     seconds_ == seconds));
    }
    body_.Children().Append(row);
    auto selectRow = Grid();
    selectRow.ColumnDefinitions().Append(theme::Col(1));
    selectRow.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    selectRow.ColumnSpacing(10);
    ComboBox picker;
    picker.HorizontalAlignment(HorizontalAlignment::Stretch);
    picker.PlaceholderText(hstring(Localizer::T(L"Ayrıntılı bir metrik seç")));
    std::vector<std::pair<std::wstring, std::wstring>> choices;
    auto snapshot = monitor_.Latest();
    if (snapshot) {
        for (const auto& r : snapshot->readings) {
            if (r.unit.empty()) continue;
            auto key = HistoryMetricKey(r);
            if (std::ranges::none_of(choices, [&](const auto& choice) { return choice.first == key; }))
                choices.emplace_back(std::move(key), r.unit);
        }
    }
    std::ranges::sort(choices, [](auto& a, auto& b) { return a.first < b.first; });
    int selected = -1;
    for (size_t i = 0; i < choices.size(); ++i) {
        picker.Items().Append(box_value(hstring(Localizer::T(choices[i].first))));
        if (choices[i].first == selectedHistory_) selected = static_cast<int>(i);
    }
    picker.SelectedIndex(selected);
    picker.SelectionChanged([this, choices](auto&& sender, auto&&) {
        auto index = sender.template as<ComboBox>().SelectedIndex();
        if (index >= 0 && static_cast<size_t>(index) < choices.size()) {
            selectedHistory_ = choices[index].first;
            selectedHistoryUnit_ = choices[index].second;
            monitor_.SetHistoryMetric(selectedHistory_);
            BuildPage();
        }
    });
    selectRow.Children().Append(picker);
    auto reset = Button(L"Canlı geçmişi sıfırla", [this] { monitor_.ResetHistory(); });
    // Reset only clears the in-memory history shown by the current session.
    Grid::SetColumn(reset, 1);
    selectRow.Children().Append(reset);
    body_.Children().Append(selectRow);
    if (!selectedHistory_.empty())
        body_.Children().Append(ChartCard(L"Seçilen metrik", {{selectedHistory_, palette_.accent}}, selectedHistoryUnit_ == L"B/s", 240, false, selectedHistoryUnit_));
    AddChart(L"Sistem kullanımı", {{L"CPU", palette_.cpu}, {L"RAM", palette_.ram}, {L"GPU", palette_.gpu}, {L"Disk", palette_.disk}}, false, 245);
    AddChart(L"Ağ aktarımı", {{L"İndirme", palette_.network}, {L"Yükleme", palette_.ram}}, true, 200);
    AddChart(L"Depolama aktarımı", {{L"Okuma", palette_.network}, {L"Yazma", palette_.disk}}, true, 200);
}

void Dashboard::BuildTrace() {
    Header(L"ETW Tanılama", L"Windows sistem günlükçüsü · süreç/izlek, disk ve ağ olayları");
    auto row = Stack(true);
    row.Children().Append(Button(L"Kayıt başlat",
                                 [this] {
                                     trace_.Start();
                                     UpdateTable();
                                 },
                                 true));
    row.Children().Append(Button(L"Kayıt durdur", [this] {
        trace_.Stop();
        UpdateTable();
    }));
    body_.Children().Append(row);
    table_ = Stack(false, 8);
    body_.Children().Append(table_);
}

void Dashboard::BuildFrames() {
    Header(L"Kare analizi", L"PresentMon · DirectX, Vulkan ve sunum zincirleri");
    auto controls = Stack(false, 12);
    ComboBox picker;
    picker.HorizontalAlignment(HorizontalAlignment::Stretch);
    picker.PlaceholderText(hstring(Localizer::T(L"Ölçülecek işlemi seç")));
    std::vector<Process> processes;
    auto latest = monitor_.Latest();
    if (latest)
        for (auto& p : latest->processes)
            if (p.pid && p.created) processes.push_back(p);
    std::ranges::sort(processes, [](auto& a, auto& b) { return a.name < b.name; });
    int selected = -1;
    for (size_t i = 0; i < processes.size(); ++i) {
        auto& p = processes[i];
        picker.Items().Append(box_value(hstring(p.name + L" (" + std::to_wstring(p.pid) + L")")));
        if (frameTargetPid_ ? p.pid == frameTargetPid_ : p.pid == GetCurrentProcessId()) selected = static_cast<int>(i);
    }
    picker.SelectedIndex(selected);
    controls.Children().Append(picker);
    auto row = Stack(true, 8);
    ComboBox duration;
    for (auto label : {L"10 saniye", L"30 saniye", L"60 saniye"}) duration.Items().Append(box_value(hstring(Localizer::T(label))));
    duration.SelectedIndex(0);
    row.Children().Append(duration);
    row.Children().Append(Button(L"Kare kaydını başlat",
                                 [this, picker, duration, processes] {
                                     int i = picker.SelectedIndex();
                                     if (i >= 0 && static_cast<size_t>(i) < processes.size()) {
                                         const auto& p = processes[i];
                                         const int times[] = {10, 30, 60};
                                         frames_.Start(p.pid, p.created, times[std::clamp(duration.SelectedIndex(), 0, 2)]);
                                         UpdateTable();
                                     }
                                 },
                                 true));
    row.Children().Append(Button(L"İptal", [this] {
        frames_.Cancel();
        UpdateTable();
    }));
    controls.Children().Append(row);
    controls.Children().Append(Text(L"Uygulama FPS, gösterim FPS, P99 kare süresi, en yavaş %1 ve düşen kareler.", 12, true));
    body_.Children().Append(Card(controls, 12));
    table_ = Stack(false, 8);
    body_.Children().Append(table_);
    if (!frameTargetName_.empty()) {
        body_.Children().InsertAt(1, Text(Localizer::T(L"Seçilen hedef") + L": " + frameTargetName_ + L" (" + std::to_wstring(frameTargetPid_) + L")", 12, true));
    }
}

void Dashboard::UpdateFileSizeText() {
    if (!fileSizeText_) return;
    std::error_code ec;
    const auto path = DataPath() / L"history.sqlite";
    const auto size = std::filesystem::file_size(path, ec);
    std::wstring info = ec ? Localizer::T(L"SQLite geçmiş veritabanı · henüz oluşturulmadı")
                           : Localizer::T(L"SQLite geçmiş veritabanı") + L" · " + FormatBytes(static_cast<double>(size));
    fileSizeText_.Text(hstring(info));
}

void Dashboard::ClearHistoryDatabase() {
    const auto question = Localizer::T(L"SQLite geçmiş veritabanındaki tüm kayıtlar kalıcı olarak silinecek. Devam edilsin mi?");
    if (hwnd_ && MessageBoxW(hwnd_, question.c_str(), L"SysMonitor Ultimate", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    historyClearPending_ = true;
    historyClearRevision_ = snap_ ? snap_->historyRevision : 0;
    monitor_.ClearHistory();
    if (status_) status_.Text(hstring(Localizer::T(L"Geçmiş veritabanı temizleniyor…")));
    UpdateFileSizeText();
}

void Dashboard::BuildSettings() {
    Header(L"Ayarlar", L"İzleme ve yerel veri ayarları");
    auto p = Stack(false, 8);
    p.Children().Append(Text(L"Görünüm", 18, false, 600));
    p.Children().Append(Button(dark_ ? L"Açık temaya geç" : L"Koyu temaya geç", [this] {
        dark_ = !dark_;
        SaveSettings();
        ApplyBackdrop();
        BuildShell();
    }));
    p.Children().Append(Text(L"Örnekleme aralığı üst çubuktaki listeden değiştirilir.", 13, true));
    auto languageRow = Stack(true, 10);
    languageRow.Children().Append(Text(L"Dil", 14, false, 600));
    ComboBox language;
    language.Items().Append(box_value(hstring(L"Türkçe")));
    language.Items().Append(box_value(hstring(L"English")));
    language.SelectedIndex(Localizer::Language() == L"en" ? 1 : 0);
    language.MinWidth(140);
    language.SelectionChanged([this](auto&& sender, auto&&) {
        auto selected = sender.template as<ComboBox>();
        const auto next = selected.SelectedIndex() == 1 ? L"en" : L"tr";
        if (Localizer::Language() != next) {
            Localizer::SetLanguage(next);
            SaveSettings();
            monitor_.RefreshInventory();
            BuildShell();
        }
    });
    languageRow.Children().Append(language);
    p.Children().Append(languageRow);
    p.Children().Append(Text(L"Veri dizini", 14, false, 600));
    auto loc = Text(DataPath().wstring(), 13, true);
    loc.TextWrapping(TextWrapping::Wrap);
    p.Children().Append(loc);
    auto dataButtons = Stack(true, 8);
    dataButtons.Children().Append(Button(L"Veri klasörünü aç", [this] {
        if (hwnd_) ShellExecuteW(hwnd_, L"open", DataPath().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }));
    dataButtons.Children().Append(Button(L"SQLite veritabanını temizle", [this] { ClearHistoryDatabase(); }));
    p.Children().Append(dataButtons);
    fileSizeText_ = Text(L"", 13, true);
    p.Children().Append(fileSizeText_);
    UpdateFileSizeText();
    auto reports = Stack(true, 8);
    for (auto format : {L"CSV", L"JSON", L"HTML"})
        reports.Children().Append(Button(format, [this, format] { Export(format); }, std::wstring_view(format) == L"HTML"));
    p.Children().Append(Text(L"Sistem raporu oluştur", 14, false, 600));
    p.Children().Append(reports);
    p.Children().Append(Button(L"Donanım envanterini yeniden oku", [this] { monitor_.RefreshInventory(); }));
    controls::ToggleSwitch compactTop;
    compactTop.Header(box_value(hstring(Localizer::T(L"Mini modda her zaman üstte tut"))));
    compactTop.IsOn(compactTopmost_);
    compactTop.Toggled([this](auto&& sender, auto&&) {
        compactTopmost_ = sender.template as<controls::ToggleSwitch>().IsOn();
        SaveSettings();
        ApplyCompactTopmost();
    });
    p.Children().Append(compactTop);
    controls::ToggleSwitch alertsNotify;
    alertsNotify.Header(box_value(hstring(Localizer::T(L"Alarmlarda sistem bildirimi göster"))));
    alertsNotify.IsOn(settings_.alertsNotify);
    alertsNotify.Toggled([this](auto&& sender, auto&&) {
        settings_.alertsNotify = sender.template as<controls::ToggleSwitch>().IsOn();
        SaveSettings();
    });
    p.Children().Append(alertsNotify);
    const bool english = Localizer::Language() == L"en";
    for (auto* toggle : {&compactTop, &alertsNotify}) {
        toggle->OnContent(box_value(hstring(english ? L"On" : L"Açık")));
        toggle->OffContent(box_value(hstring(english ? L"Off" : L"Kapalı")));
    }
    p.Children().Append(Text(L"Teknolojiler", 18, false, 600));
    p.Children().Append(Text(L"C++23 · WinUI 3 · Windows App SDK 2.7.2 · PDH · DXGI · Native Windows API · AMD ADLX · SQLite", 13, true));
    body_.Children().Append(Card(p, 15));
}

void Dashboard::UpdateDiagnosticsTable() {
    if (!table_ || !snap_) return;
    table_.Children().Clear();
    if (page_ == L"Alarmlar") {
        if (snap_->alerts.empty())
            table_.Children().Append(Card(Text(L"Henüz eşik olayı yok. CPU, RAM ve disk için 10 saniyelik eşik denetimi etkin.", 14, true)));
        for (auto i = snap_->alerts.rbegin(); i != snap_->alerts.rend(); ++i)
            AddFields({i->metric + L" · " + i->status, {{L"Saat", i->time}, {L"Değer", FormatMetric(i->value, L"%")}, {L"Eşik", FormatMetric(i->threshold, L"%")}}});
        return;
    }
    if (page_ == L"Kare analizi") {
        table_.Children().Append(Card(Text(frames_.Status(), 14, true)));
        for (auto& group : frames_.Summary()) AddFields(group);
        return;
    }
    if (page_ == L"Tanılama") {
        table_.Children().Append(Card(Text(trace_.Status(), 14, true)));
        for (auto& group : trace_.Summary()) AddFields(group);
        return;
    }
}

} // namespace sysmon::ui
