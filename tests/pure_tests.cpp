#include "../src/core/monitor.hpp"
#include "../src/ui/localization.hpp"
#include "../src/ui/settings_store.hpp"
#include "../src/windows/smbios.hpp"
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace sysmon;
namespace {
int checks = 0;
void Check(bool condition, const char* label) {
    if (!condition) throw std::runtime_error(label);
    ++checks;
}
}

int main() {
    try {
        Check(FormatNumber(12.5, 1) == L"12.5", "format number precision");
        Check(FormatNumber(std::numeric_limits<double>::quiet_NaN(), 1) == L"—", "format non finite");
        Check(ComputeNiceScale(0, true).max == 1024.0, "nice scale binary zero");
        Check(ui::Localizer::IsEnglish(), "localization default english");
        ui::Localizer::SetLanguage(L"tr");
        Check(ui::Localizer::T(L"Genel Bakış") == L"Genel Bakış", "localization turkish passthrough");
        ui::Localizer::SetLanguage(L"en");
        Check(ui::Localizer::T(L"Genel Bakış") == L"Overview", "localization english dictionary");
        auto settings = ui::SettingsStore::Parse(LR"({"interval":500,"dpi":120,"dark":false})");
        Check(settings.interval == 500 && settings.dpi == 120 && !settings.dark, "settings parse");
        auto roundtrip = ui::SettingsStore::Parse(ui::SettingsStore::Serialize(settings));
        Check(roundtrip.dpi == 120 && roundtrip.interval == 500, "settings dpi roundtrip");
        const std::vector<uint8_t> bios{2, 7, 1, 0, 1, 2, 3, 'M', 'S', 'I', 0, 'X', '5', '7', '0', 0, '1', 0, 0, 127, 4, 2, 0, 0, 0};
        auto parsed = ParseSmbios(bios);
        Check(parsed.size() == 1 && parsed.front().fields.size() >= 3, "smbios parse");
        std::cout << checks << " pure checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
