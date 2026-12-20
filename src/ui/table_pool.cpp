#include "table_pool.hpp"
#include "localization.hpp"

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;

void TablePool::Reset(controls::StackPanel const& host) {
    host_ = host;
    slots_.clear();
    fixedPrefix_ = host ? host.Children().Size() : 0;
}

RowSlot& TablePool::Slot(size_t index) {
    while (slots_.size() <= index) {
        auto slot = std::make_shared<RowSlot>();
        slot->border = Border();
        slot->grid = Grid();
        slot->border.Child(slot->grid);
        slot->border.CornerRadius({6, 6, 6, 6});
        slot->border.Padding({6, 3, 6, 3});
        if (host_) {
            const uint32_t position = static_cast<uint32_t>(fixedPrefix_ + slots_.size());
            if (position < host_.Children().Size()) {
                host_.Children().InsertAt(position, slot->border);
            } else {
                host_.Children().Append(slot->border);
            }
        }
        slots_.push_back(std::move(slot));
    }
    RowSlot& slot = *slots_[index];
    slot.border.Visibility(Visibility::Visible);
    return slot;
}

void TablePool::ShowOnly(size_t count) {
    for (size_t i = 0; i < slots_.size(); ++i) {
        slots_[i]->border.Visibility(i < count ? Visibility::Visible : Visibility::Collapsed);
    }
}

void TablePool::HideAll() {
    ShowOnly(0);
}

void TablePool::ClearExtras() {
    if (!host_) {
        return;
    }
    const size_t keep = fixedPrefix_ + slots_.size();
    while (host_.Children().Size() > keep) {
        host_.Children().RemoveAtEnd();
    }
}

void TablePool::SetCellText(TextCell& cell, std::wstring const& text) {
    if (cell.set && cell.previous == text) {
        return;
    }
    cell.set = true;
    cell.previous = text;
    if (cell.view) {
        cell.view.Text(hstring(Localizer::T(text)));
    }
}

void TablePool::SetBlockText(controls::TextBlock const& view, std::wstring& cache, bool& valid,
                             std::wstring const& text) {
    if (valid && cache == text) {
        return;
    }
    valid = true;
    cache = text;
    if (view) {
        view.Text(hstring(text));
    }
}

} // namespace sysmon::ui
