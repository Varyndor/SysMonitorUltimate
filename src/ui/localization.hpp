#pragma once
#include <string>
#include <string_view>

namespace sysmon::ui {

class Localizer {
public:
    static std::wstring_view Language();
    static void SetLanguage(std::wstring_view language);
    static std::wstring T(std::wstring_view turkish);
};

} // namespace sysmon::ui
