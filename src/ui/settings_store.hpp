#pragma once
#include <climits>
#include <filesystem>
#include <string>
#include <string_view>

namespace sysmon::ui {

struct AppSettings {
    bool dark{true};
    int interval{1000};
    double cpuThreshold{90.0};
    double ramThreshold{90.0};
    double diskThreshold{95.0};
    bool compactTopmost{true};
    bool alertsNotify{true};
    std::wstring language{L"en"};
    int x{INT_MIN};
    int y{INT_MIN};
    int width{1460};
    int height{920};
    bool maximized{false};
    int dpi{96};
};

class SettingsStore {
public:
    static AppSettings Defaults();
    static AppSettings Parse(std::wstring_view json);
    static AppSettings ParseUtf8(std::string_view json);
    static AppSettings Load(const std::filesystem::path& file);
    static std::wstring Serialize(const AppSettings& settings);
    static bool Save(const std::filesystem::path& file, const AppSettings& settings);
};

} // namespace sysmon::ui
