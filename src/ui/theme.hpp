#pragma once
#include "../core/monitor.hpp"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <algorithm>
#include <cwctype>
#include <map>
#include <string>
#include <string_view>

namespace sysmon::ui {
namespace x = winrt::Microsoft::UI::Xaml;
namespace controls = x::Controls;
namespace media = x::Media;
using winrt::Windows::UI::Color;

struct Palette {
    Color background, side, surface, secondary, edge, fg, muted, accent, cpu, ram, gpu, disk, network;
};

namespace theme {
Color RGBc(unsigned r, unsigned g, unsigned b);
x::Thickness Pad(double v);
x::Thickness Margin(double l, double t, double r, double b);
controls::ColumnDefinition Col(double n, x::GridUnitType type = x::GridUnitType::Star);
controls::RowDefinition Row(double n, x::GridUnitType type = x::GridUnitType::Star);
std::wstring Lower(std::wstring s);
bool Match(std::wstring_view value, std::wstring_view filter);
class FilterQuery {
public:
    explicit FilterQuery(std::wstring_view text) : lowered_(Lower(std::wstring(text))) {}
    bool empty() const noexcept { return lowered_.empty(); }
    bool Matches(std::wstring_view value) const {
        if (lowered_.empty()) return true;
        return std::search(value.begin(), value.end(), lowered_.begin(), lowered_.end(),
                           [](wchar_t a, wchar_t b) { return towlower(a) == b; }) != value.end();
    }
private:
    std::wstring lowered_;
};
std::wstring FieldValue(const Inventory* inventory, std::wstring_view page, std::wstring_view prefix,
                        std::wstring_view name);
std::wstring MetricText(const Snapshot& snapshot, std::wstring_view id);
void CopyTextToClipboard(std::wstring_view text);
void SetCachedText(controls::TextBlock const& view, std::map<std::wstring, std::wstring>& cache,
                   const std::wstring& key, const std::wstring& text);
} // namespace theme
} // namespace sysmon::ui
