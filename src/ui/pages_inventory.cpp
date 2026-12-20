#include <winrt/Microsoft.UI.Xaml.Input.h>
#include "dashboard.hpp"
#include <windows.h>
#include <algorithm>
#include <cwchar>
#include <string>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;

namespace {
bool InEventTimeRange(const Group& group, long long seconds) {
    if (seconds <= 0) return true;
    std::wstring timestamp;
    for (auto& [name, value] : group.fields) {
        if (name == L"Zaman") {
            timestamp = value;
            break;
        }
    }
    if (timestamp.empty()) return true;
    unsigned year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (swscanf_s(timestamp.c_str(), L"%u-%u-%u %u:%u:%u", &year, &month, &day, &hour, &minute, &second) != 6) return true;
    SYSTEMTIME st{};
    st.wYear = static_cast<WORD>(year);
    st.wMonth = static_cast<WORD>(month);
    st.wDay = static_cast<WORD>(day);
    st.wHour = static_cast<WORD>(hour);
    st.wMinute = static_cast<WORD>(minute);
    st.wSecond = static_cast<WORD>(second);
    FILETIME fileTime{};
    if (!SystemTimeToFileTime(&st, &fileTime)) return true;
    ULARGE_INTEGER eventTime{};
    eventTime.LowPart = fileTime.dwLowDateTime;
    eventTime.HighPart = fileTime.dwHighDateTime;
    FILETIME nowFileTime{};
    GetSystemTimeAsFileTime(&nowFileTime);
    ULARGE_INTEGER now{};
    now.LowPart = nowFileTime.dwLowDateTime;
    now.HighPart = nowFileTime.dwHighDateTime;
    const uint64_t window = static_cast<uint64_t>(seconds) * 10000000ULL;
    return now.QuadPart >= eventTime.QuadPart && now.QuadPart - eventTime.QuadPart <= window;
}
} // namespace

void Dashboard::BuildInventory() {
    Header(page_, L"Windows, WMI ve yerel donanım sağlayıcıları");
    if (page_ == L"Olaylar") {
        auto levels = Stack(true, 6);
        levels.VerticalAlignment(VerticalAlignment::Center);
        for (auto label : {L"Tümü", L"Kritik", L"Hata", L"Uyarı"}) {
            const std::wstring level = label;
            levels.Children().Append(Button(level,
                                            [this, level] {
                                                eventLevelFilter_ = level;
                                                offset_ = 0;
                                                BuildPage();
                                            },
                                            eventLevelFilter_ == level));
        }
        auto loadMore = Button(L"Daha fazla yükle", [this] {
            eventLimit_ = std::min(600, eventLimit_ * 2);
            monitor_.RequestEvents(eventLimit_);
            BuildPage();
        });
        levels.Children().Append(loadMore);
        const std::wstring channelLabel =
            Localizer::Language() == L"en"
                ? std::to_wstring(eventLimit_) + L" events per channel"
                : L"Kanal başına " + std::to_wstring(eventLimit_) + L" olay";
        levels.Children().Append(Text(channelLabel, 12, true));
        body_.Children().Append(levels);
        auto ranges = Stack(true, 8);
        ranges.Children().Append(Text(L"Zaman aralığı", 12, true, 600));
        ComboBox range;
        const wchar_t* options[] = {L"Tüm zamanlar", L"Son 1 saat", L"Son 24 saat", L"Son 7 gün"};
        for (auto option : options) range.Items().Append(box_value(hstring(Localizer::T(option))));
        int selected = 0;
        for (int i = 0; i < 4; ++i) {
            if (eventRangeFilter_ == options[i]) selected = i;
        }
        range.SelectedIndex(selected);
        range.MinWidth(150);
        range.SelectionChanged([this](auto&& sender, auto&&) {
            auto combo = sender.template as<ComboBox>();
            const wchar_t* values[] = {L"Tüm zamanlar", L"Son 1 saat", L"Son 24 saat", L"Son 7 gün"};
            const int index = combo.SelectedIndex();
            if (index >= 0 && index < 4) {
                eventRangeFilter_ = values[index];
                offset_ = 0;
                UpdateTable();
            }
        });
        ranges.Children().Append(range);
        body_.Children().Append(ranges);
    }
    FilterControls(false);
    table_ = Stack(false, 10);
    body_.Children().Append(table_);
    auto row = Stack(true);
    row.Children().Append(Button(L"Önceki", [this] {
        offset_ = offset_ >= 16 ? offset_ - 16 : 0;
        UpdateTable();
    }));
    pagination_ = Text(L"", 13, true);
    pagination_.VerticalAlignment(VerticalAlignment::Center);
    row.Children().Append(pagination_);
    row.Children().Append(Button(L"Sonraki", [this] {
        offset_ += 16;
        UpdateTable();
    }));
    body_.Children().Append(row);
}

void Dashboard::UpdateInventoryTable() {
    if (!table_ || !snap_) return;
    table_.Children().Clear();
    if (!inv_ || !inv_->ready) {
        table_.Children().Append(Card(Text(L"Donanım ve Windows envanteri arka planda hazırlanıyor", 15, true)));
        return;
    }
    auto it = inv_->pages.find(page_);
    if (it == inv_->pages.end()) {
        table_.Children().Append(Card(Text(L"Bu sağlayıcı erişilebilir veri bildirmedi.", 14, true)));
        return;
    }
    std::wstring levelFilter;
    if (page_ == L"Olaylar" && eventLevelFilter_ != L"Tümü") {
        levelFilter = eventLevelFilter_ == L"Kritik" ? L"1" : eventLevelFilter_ == L"Hata" ? L"2" : L"3";
    }
    long long rangeSeconds = 0;
    if (page_ == L"Olaylar") {
        if (eventRangeFilter_ == L"Son 1 saat") rangeSeconds = 3600;
        else if (eventRangeFilter_ == L"Son 24 saat") rangeSeconds = 86400;
        else if (eventRangeFilter_ == L"Son 7 gün") rangeSeconds = 604800;
    }
    std::vector<const Group*> groups;
    for (auto& group : it->second) {
        if (!levelFilter.empty()) {
            bool matchesLevel = false;
            for (auto& [name, value] : group.fields) {
                if (name == L"Seviye" && value == levelFilter) {
                    matchesLevel = true;
                    break;
                }
            }
            if (!matchesLevel) continue;
        }
        if (rangeSeconds > 0 && !InEventTimeRange(group, rangeSeconds)) continue;
        bool match = theme::Match(group.name, filter_);
        if (!match) {
            for (auto& [name, value] : group.fields) {
                if (theme::Match(name, filter_) || theme::Match(value, filter_)) {
                    match = true;
                    break;
                }
            }
        }
        if (match) groups.push_back(&group);
    }
    if (offset_ >= groups.size()) offset_ = groups.empty() ? 0 : (groups.size() - 1) / 16 * 16;
    for (size_t i = offset_; i < groups.size() && i < offset_ + 16; ++i) AddFields(*groups[i]);
    if (pagination_) {
        const std::wstring range = std::to_wstring(groups.empty() ? 0 : offset_ + 1) + L"–" +
                                   std::to_wstring(std::min(offset_ + 16, groups.size()));
        if (Localizer::Language() == L"en") {
            pagination_.Text(hstring(std::to_wstring(groups.size()) + L" records · " + range));
        } else {
            pagination_.Text(hstring(std::to_wstring(groups.size()) + L" kayıt · " + range));
        }
    }
}

void Dashboard::AddFields(Group const& group) {
    auto p = Stack(false, 7);
    p.Children().Append(Text(group.name, 15, false, 650));
    for (auto& [name, value] : group.fields) {
        if (value.empty()) continue;
        uint32_t pid = 0;
        const Process* owner = nullptr;
        if (name == L"PID" || name.starts_with(L"PID ")) {
            try {
                const std::wstring raw = name == L"PID" ? value : name.substr(4);
                pid = static_cast<uint32_t>(std::stoul(raw));
            } catch (...) {
                pid = 0;
            }
            if (pid) owner = FindProcess(pid);
        }
        std::wstring displayName = name, displayValue = value;
        if (name == L"Seviye") {
            if (value == L"1") displayValue = Localizer::T(L"Kritik");
            else if (value == L"2") displayValue = Localizer::T(L"Hata");
            else if (value == L"3") displayValue = Localizer::T(L"Uyarı");
        }
        if (owner) {
            if (name == L"PID") {
                displayValue = owner->name + L" (" + value + L")";
            } else {
                displayName = owner->name + L" (" + std::to_wstring(pid) + L")";
            }
        }
        auto row = Grid();
        row.ColumnDefinitions().Append(theme::Col(2));
        row.ColumnDefinitions().Append(theme::Col(3));
        row.ColumnSpacing(9);
        row.Children().Append(Text(displayName, 13, true));
        auto field = Text(displayValue, 13);
        field.TextWrapping(TextWrapping::Wrap);
        if (owner) field.Foreground(Brush(palette_.accent));
        Grid::SetColumn(field, 1);
        row.Children().Append(field);
        if (owner) {
            const uint64_t created = owner->created;
            row.Tapped([this, pid, created](auto&&, auto&&) { OpenInspection(pid, created); });
        }
        p.Children().Append(row);
    }
    table_.Children().Append(Card(p, 12));
}

} // namespace sysmon::ui
