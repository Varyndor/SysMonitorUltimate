#pragma once
#include <atomic>
#include <string>
#include <string_view>

namespace sysmon::ui {

enum class Lang { Tr, En };

class Localizer {
public:
    static Lang Current() noexcept { return current_.load(std::memory_order_acquire); }
    static bool IsEnglish() noexcept { return Current() == Lang::En; }
    static void SetLanguage(std::wstring_view language) {
        current_.store(language == L"tr" ? Lang::Tr : Lang::En, std::memory_order_release);
    }
    static std::wstring T(std::wstring_view turkish);
private:
    static inline std::atomic<Lang> current_{Lang::En};
};

} // namespace sysmon::ui
