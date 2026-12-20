#pragma once
#include <winrt/Windows.Foundation.Collections.h>
#include "theme.hpp"
#include <memory>
#include <string>
#include <vector>

namespace sysmon::ui {

struct TextCell {
    controls::TextBlock view{nullptr};
    std::wstring previous;
    bool set{false};
};

struct RowTag {
    uint32_t pid{};
    uint64_t created{};
    std::wstring name;
    std::wstring path;
};

struct RowSlot : std::enable_shared_from_this<RowSlot> {
    controls::Border border{nullptr};
    controls::Grid grid{nullptr};
    bool built{};
    int parity{-1};
    // Process identity cell (icon + name)
    controls::StackPanel identity{nullptr};
    controls::Border iconTile{nullptr};
    controls::Image icon{nullptr};
    controls::TextBlock letter{nullptr};
    controls::TextBlock name{nullptr};
    media::ImageSource iconSource{nullptr};
    std::wstring previousIconPath;
    bool iconShown{};
    std::wstring previousName, previousLetter;
    bool hasName{}, hasLetter{};
    int letterParity{-1};
    std::vector<TextCell> cells;
    controls::MenuFlyout menu{nullptr};
    RowTag tag;
    RowTag contextTag;
    std::wstring automationText;
};

class TablePool {
public:
    void Reset(controls::StackPanel const& host);
    RowSlot& Slot(size_t index);
    void ShowOnly(size_t count);
    void HideAll();
    void ClearExtras();
    controls::StackPanel Host() const noexcept { return host_; }
    bool Ready() const noexcept { return host_ != nullptr; }
    static void SetCellText(TextCell& cell, std::wstring const& text);
    static void SetBlockText(controls::TextBlock const& view, std::wstring& cache, bool& valid,
                             std::wstring const& text);

private:
    controls::StackPanel host_{nullptr};
    std::vector<std::shared_ptr<RowSlot>> slots_;
    size_t fixedPrefix_{};
};

} // namespace sysmon::ui
