#include "theme.hpp"
#include "dashboard.hpp"
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <windows.h>
#include <cwctype>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;
using namespace media;

namespace theme {
Color RGBc(unsigned r, unsigned g, unsigned b) {
    return {255, static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b)};
}
Thickness Pad(double v) {
    return {v, v, v, v};
}
Thickness Margin(double l, double t, double r, double b) {
    return {l, t, r, b};
}
ColumnDefinition Col(double n, GridUnitType type) {
    ColumnDefinition c;
    c.Width({n, type});
    return c;
}
RowDefinition Row(double n, GridUnitType type) {
    RowDefinition r;
    r.Height({n, type});
    return r;
}
std::wstring Lower(std::wstring s) {
    for (auto& c : s) {
        c = static_cast<wchar_t>(towlower(c));
    }
    return s;
}
bool Match(std::wstring_view value, std::wstring_view filter) {
    if (filter.empty()) return true;
    const FilterQuery query{filter};
    return query.Matches(value);
}
std::wstring FieldValue(const Inventory* inventory, std::wstring_view page, std::wstring_view prefix,
                        std::wstring_view name) {
    if (!inventory) {
        return {};
    }
    auto p = inventory->pages.find(std::wstring(page));
    if (p == inventory->pages.end()) {
        return {};
    }
    for (const auto& group : p->second) {
        if (group.name.starts_with(prefix)) {
            for (const auto& [key, value] : group.fields) {
                if (key == name && !value.empty()) {
                    return value;
                }
            }
        }
    }
    return {};
}
std::wstring MetricText(const Snapshot& s, std::wstring_view id) {
    if (id == L"CPU") return FormatMetric(s.cpu, L"%");
    if (id == L"RAM") return FormatMetric(s.ram, L"%");
    if (id == L"GPU") return FormatMetric(s.gpu, L"%");
    if (id == L"Disk") return FormatMetric(s.disk, L"%");
    if (id == L"İndirme") return FormatRate(s.download);
    if (id == L"Yükleme") return FormatRate(s.upload);
    if (id == L"Okuma") return FormatRate(s.read);
    if (id == L"Yazma") return FormatRate(s.write);
    if (id == L"RAM toplam") return FormatBytes(static_cast<double>(s.ramTotal));
    if (id == L"RAM kullanılan") return s.ramTotal ? FormatBytes(static_cast<double>(s.ramTotal - s.ramAvailable)) : L"—";
    if (id == L"RAM uygun") return FormatBytes(static_cast<double>(s.ramAvailable));
    if (id == L"Commit") return FormatBytes(static_cast<double>(s.commitTotal));
    if (id == L"Commit limit") return FormatBytes(static_cast<double>(s.commitLimit));
    if (id == L"Önbellek") return FormatBytes(static_cast<double>(s.cache));
    if (id == L"Kernel paged") return FormatBytes(static_cast<double>(s.kernelPaged));
    if (id == L"Kernel nonpaged") return FormatBytes(static_cast<double>(s.kernelNonpaged));
    if (id == L"Uptime") return s.serial ? FormatDuration(s.uptime) : L"—";
    if (id == L"İşlem sayısı") return s.serial ? std::to_wstring(s.processes ? s.processes->size() : 0) : L"—";
    if (id == L"Bağlantı sayısı") return s.serial ? std::to_wstring(s.connections ? s.connections->size() : 0) : L"—";
    if (id == L"Toplama süresi") return s.serial ? FormatNumber(s.reportMs, 1) + L" ms" : L"—";
    if (id == L"CPU sıcaklık") return FormatMetric(MaxReadingValue(s, L"CPU sıcaklığı", L"Sensörler"), L"°C");
    if (id == L"CPU güç") return FormatMetric(MaxReadingValue(s, L"CPU PPT", L"Sensörler", L"W"), L"W");
    if (id == L"GPU sıcaklık") return FormatMetric(MaxReadingValue(s, L"GPU sıcaklığı", L"Sensörler"), L"°C");
    if (id == L"GPU hotspot") return FormatMetric(MaxReadingValue(s, L"GPU hotspot", L"Sensörler"), L"°C");
    if (id == L"GPU güç") return FormatMetric(MaxReadingValue(s, L"GPU güç", L"Sensörler", L"W"), L"W");
    if (id == L"CPU zirve frekans") return FormatMetric(MaxReadingValue(s, L"CPU zirve etkin frekans", L"Sensörler", L"MHz"), L"MHz");
    if (id == L"GPU frekans") return FormatMetric(MaxReadingValue(s, L"GPU saat hızı", L"Sensörler", L"MHz"), L"MHz");
    if (id == L"CPU voltaj") return FormatMetric(MaxReadingValue(s, L"CPU ortalama çekirdek voltajı", L"Sensörler", L"V"), L"V");
    if (id == L"GPU fan") {
        auto rpm = MaxReadingValue(s, L"Fan", L"Sensörler", L"RPM");
        if (rpm) return FormatMetric(rpm, L"RPM");
        return FormatMetric(MaxReadingValue(s, L"Fan hızı", L"Sensörler", L"%"), L"%");
    }
    if (id == L"NVMe sıcaklık") {
        Number value;
        for (const auto& r : s.readings) {
            if (r.entity == L"Sensörler" && r.label.find(L"NVMe SMART") != r.label.npos && r.unit == L"°C" && r.value &&
                (!value || *r.value > *value)) {
                value = r.value;
            }
        }
        return FormatMetric(value, L"°C");
    }
    return L"—";
}
void CopyTextToClipboard(std::wstring_view text) {
    if (!OpenClipboard(nullptr)) {
        return;
    }
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* target = GlobalLock(memory)) {
            memcpy(target, text.data(), text.size() * sizeof(wchar_t));
            static_cast<wchar_t*>(target)[text.size()] = L'\0';
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory)) {
                GlobalFree(memory);
            }
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
}
void SetCachedText(TextBlock const& view, std::map<std::wstring, std::wstring>& cache,
                   const std::wstring& key, const std::wstring& text) {
    auto it = cache.find(key);
    if (it != cache.end() && it->second == text) {
        return;
    }
    cache[key] = text;
    if (view) {
        view.Text(hstring(text));
    }
}
} // namespace theme

SolidColorBrush Dashboard::Brush(Color c) const {
    return SolidColorBrush(c);
}
TextBlock Dashboard::Text(std::wstring_view text, double size, bool secondary, int weight) const {
    TextBlock out;
    out.Text(hstring(Localizer::T(text)));
    out.FontFamily(media::FontFamily(L"Segoe UI Variable Text"));
    out.FontSize(size);
    out.Foreground(Brush(secondary ? palette_.muted : palette_.fg));
    out.FontWeight({static_cast<uint16_t>(weight)});
    out.TextTrimming(TextTrimming::CharacterEllipsis);
    return out;
}
StackPanel Dashboard::Stack(bool horizontal, double spacing) const {
    StackPanel p;
    p.Orientation(horizontal ? Orientation::Horizontal : Orientation::Vertical);
    p.Spacing(spacing);
    return p;
}
Border Dashboard::Card(UIElement const& child, double padding) const {
    Border b;
    b.Background(Brush(palette_.surface));
    b.BorderBrush(Brush(palette_.edge));
    b.BorderThickness(theme::Pad(1));
    b.CornerRadius({12, 12, 12, 12});
    b.Padding(theme::Pad(padding));
    b.Child(child);
    return b;
}
Button Dashboard::Button(std::wstring_view title, std::function<void()> action, bool accent) {
    controls::Button b;
    const std::wstring caption = Localizer::T(title);
    b.Content(box_value(hstring(caption)));
    x::Automation::AutomationProperties::SetName(b, hstring(caption));
    b.Background(Brush(accent ? palette_.accent : palette_.secondary));
    b.Foreground(Brush(accent ? (dark_ ? theme::RGBc(7, 27, 35) : theme::RGBc(255, 255, 255)) : palette_.fg));
    b.BorderThickness(theme::Pad(0));
    b.CornerRadius({7, 7, 7, 7});
    b.Padding({12, 8, 12, 8});
    b.Click([action = std::move(action)](auto&&, auto&&) { action(); });
    return b;
}
TextBlock Dashboard::Icon(std::wstring_view glyph, Color color, double size) const {
    auto icon = Text(glyph, size);
    icon.FontFamily(media::FontFamily(L"Segoe MDL2 Assets"));
    icon.Foreground(Brush(color));
    icon.VerticalAlignment(VerticalAlignment::Center);
    icon.HorizontalAlignment(HorizontalAlignment::Center);
    return icon;
}

} // namespace sysmon::ui
