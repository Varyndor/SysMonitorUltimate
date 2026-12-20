#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Windows.System.h>
#include "dashboard.hpp"
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <functional>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;
namespace shapes = x::Shapes;

namespace {
constexpr const wchar_t* kProcessKeys[] = {L"Ad", L"PID", L"CPU", L"RAM", L"GPU", L"Özel", L"GÇ", L"İzlek", L"Handle"};
constexpr const wchar_t* kProcessLabels[] = {L"İşlem", L"PID", L"CPU", L"Bellek", L"GPU", L"Özel bellek", L"G/Ç aktarımı", L"İzlek", L"Tanıtıcı"};
constexpr const wchar_t* kSortKeys[] = {L"CPU", L"RAM", L"GPU", L"PID", L"Ad", L"Özel", L"GÇ", L"İzlek", L"Handle"};
constexpr const wchar_t* kSortLabels[] = {L"CPU", L"RAM", L"GPU", L"PID", L"Ad", L"Özel bellek", L"G/Ç aktarımı", L"İzlek", L"Tanıtıcı"};

std::wstring HeaderLabel(const std::wstring& key, const std::wstring& sort, bool ascending) {
    std::wstring label = key;
    for (size_t i = 0; i < std::size(kProcessKeys); ++i) {
        if (key == kProcessKeys[i]) {
            label = Localizer::T(kProcessLabels[i]);
            break;
        }
    }
    if (sort == key) label += ascending ? L" ▲" : L" ▼";
    return label;
}
} // namespace

void Dashboard::BuildProcessHeader(bool detailed) {
    processHeaderViews_.clear();
    Grid g;
    if (detailed) {
        for (double w : {2.5, 0.65, 0.95, 1.25, 0.9, 1.1, 1.0, 0.65, 0.7}) g.ColumnDefinitions().Append(theme::Col(w));
    } else {
        for (double w : {2.9, 0.65, 0.95, 1.25, 0.9}) g.ColumnDefinitions().Append(theme::Col(w));
    }
    g.ColumnSpacing(6);
    const size_t count = detailed ? std::size(kProcessKeys) : 5;
    for (size_t i = 0; i < count; ++i) {
        auto t = Text(kProcessLabels[i], 11, true, 650);
        t.VerticalAlignment(VerticalAlignment::Center);
        t.TextAlignment(i == 0 ? TextAlignment::Left : TextAlignment::Right);
        if (detailed) {
            const std::wstring key = kProcessKeys[i];
            controls::Button headerButton;
            headerButton.Content(t);
            headerButton.Background(Brush(Color{0, 0, 0, 0}));
            headerButton.BorderThickness(theme::Pad(0));
            headerButton.Padding(theme::Pad(0));
            headerButton.MinWidth(0);
            headerButton.MinHeight(0);
            headerButton.CornerRadius({0, 0, 0, 0});
            headerButton.HorizontalAlignment(HorizontalAlignment::Stretch);
            headerButton.HorizontalContentAlignment(i == 0 ? HorizontalAlignment::Left : HorizontalAlignment::Right);
            headerButton.VerticalAlignment(VerticalAlignment::Center);
            x::Automation::AutomationProperties::SetName(headerButton, hstring(Localizer::T(kProcessLabels[i])));
            headerButton.Click([this, key](auto&&, auto&&) {
                if (sort_ == key) {
                    ascending_ = !ascending_;
                } else {
                    sort_ = key;
                    ascending_ = key == L"Ad";
                }
                UpdateProcessHeader();
                if (snap_) UpdateTable();
            });
            Grid::SetColumn(headerButton, static_cast<int>(i));
            g.Children().Append(headerButton);
            processHeaderViews_.emplace(key, t);
        } else {
            Grid::SetColumn(t, static_cast<int>(i));
            g.Children().Append(t);
            processHeaderViews_.emplace(kProcessKeys[i], t);
        }
    }
    Border b;
    b.Child(g);
    b.Background(Brush(palette_.secondary));
    b.CornerRadius({6, 6, 6, 6});
    b.Padding({6, 3, 6, 3});
    table_.Children().Append(b);
    UpdateProcessHeader();
}

void Dashboard::UpdateProcessHeader() {
    for (auto& [key, view] : processHeaderViews_) {
        view.Text(hstring(HeaderLabel(key, sort_, ascending_)));
    }
}

void Dashboard::FilterControls(bool processMode) {
    auto row = Grid();
    row.ColumnDefinitions().Append(theme::Col(1));
    row.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    row.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    row.ColumnSpacing(10);
    TextBox input;
    input.PlaceholderText(hstring(Localizer::T(L"Ara veya filtrele")));
    input.Text(hstring(filter_));
    searchBox_ = input;
    input.TextChanged([this](auto&& sender, auto&&) {
        pendingFilter_ = sender.template as<TextBox>().Text().c_str();
        if (filterTimer_) {
            filterTimer_.Stop();
            filterTimer_.Start();
        } else {
            filter_ = pendingFilter_;
            offset_ = 0;
            UpdateTable();
        }
    });
    row.Children().Append(input);
    if (processMode) {
        ComboBox sort;
        for (auto label : kSortLabels) sort.Items().Append(box_value(hstring(Localizer::T(label))));
        int selected = 0;
        for (int i = 0; i < static_cast<int>(std::size(kSortKeys)); ++i) {
            if (sort_ == kSortKeys[i]) selected = i;
        }
        sort.SelectedIndex(selected);
        sort.SelectionChanged([this](auto&& sender, auto&&) {
            auto sort = sender.template as<ComboBox>();
            int index = sort.SelectedIndex();
            if (index >= 0 && index < static_cast<int>(std::size(kSortKeys))) {
                sort_ = kSortKeys[index];
                ascending_ = sort_ == L"Ad";
                UpdateProcessHeader();
                UpdateTable();
            }
        });
        Grid::SetColumn(sort, 1);
        row.Children().Append(sort);
    }
    auto refresh = Button(L"Envanteri yenile", [this] { monitor_.RefreshInventory(); });
    Grid::SetColumn(refresh, 2);
    row.Children().Append(refresh);
    body_.Children().Append(row);
}

void Dashboard::BuildProcesses() {
    Header(L"İşlemler", L"Toplam sistem kapasitesine göre CPU, bellek, GPU ve G/Ç aktarımı");
    FilterControls(true);
    table_ = Stack(false, 2);
    BuildProcessHeader(true);
    tablePool_.Reset(table_);
    body_.Children().Append(Card(table_, 10));
    auto row = Stack(true);
    row.Children().Append(Button(L"Önceki", [this] {
        offset_ = offset_ >= 40 ? offset_ - 40 : 0;
        UpdateTable();
    }));
    pagination_ = Text(L"", 13, true);
    pagination_.VerticalAlignment(VerticalAlignment::Center);
    row.Children().Append(pagination_);
    row.Children().Append(Button(L"Sonraki", [this] {
        offset_ += 40;
        UpdateTable();
    }));
    body_.Children().Append(row);
}

void Dashboard::UpdateProcessMap() {
    processMap_.clear();
    if (snap_)
        for (auto& p : snap_->processes) processMap_[p.pid] = &p;
}

const Process* Dashboard::FindProcess(uint32_t pid) const {
    auto it = processMap_.find(pid);
    return it == processMap_.end() ? nullptr : it->second;
}

void Dashboard::OpenInspection(uint32_t pid, uint64_t created) {
    selectedPid_ = pid;
    monitor_.RequestInspection(pid, created);
    Navigate(L"İşlem Ayrıntısı");
}

void Dashboard::CopyRowPayload(RowSlot const& slot) {
    std::wstring payload = L"PID: " + std::to_wstring(slot.tag.pid);
    if (!slot.tag.path.empty()) payload += L"\r\n" + slot.tag.path;
    theme::CopyTextToClipboard(payload);
    if (status_) status_.Text(hstring(Localizer::T(L"PID ve dosya yolu panoya kopyalandı")));
}

size_t Dashboard::DrainReadyIcons() {
    size_t created = 0;
    for (auto& [path, pixels] : iconCache_.TakeReady()) {
        if (!pixels || processIcons_.contains(path)) continue;
        if (auto image = CreateIconBitmap(*pixels, 16)) {
            processIcons_.emplace(path, image);
            ++created;
        }
    }
    if (processIcons_.size() > 1024) {
        for (auto it = processIcons_.begin(); it != processIcons_.end();) {
            if (!iconCache_.Contains(it->first)) it = processIcons_.erase(it);
            else ++it;
        }
    }
    return created;
}

media::ImageSource Dashboard::ProcessIcon(std::wstring_view path) {
    if (path.empty()) return nullptr;
    std::wstring key(path);
    auto it = processIcons_.find(key);
    if (it != processIcons_.end()) {
        if (iconCache_.Contains(key)) return it->second;
        processIcons_.erase(it);
    }
    auto pixels = iconCache_.Get(key);
    if (!pixels) return nullptr;
    auto image = CreateIconBitmap(*pixels, 16);
    if (!image) return nullptr;
    processIcons_.emplace(std::move(key), image);
    return image;
}

void Dashboard::UpdateProcessTable() {
    if (!snap_ || !tablePool_.Ready()) return;
    std::vector<const Process*> processes;
    processes.reserve(snap_->processes.size());
    for (auto& p : snap_->processes) {
        if (theme::Match(p.name, filter_) || theme::Match(std::to_wstring(p.pid), filter_)) processes.push_back(&p);
    }
    const bool detailed = page_ != L"Genel Bakış";
    if (page_ == L"Genel Bakış") {
        std::ranges::stable_sort(processes, [](const Process* a, const Process* b) {
            return a->cpu.value_or(-1) > b->cpu.value_or(-1);
        });
    } else {
        auto compare = [&](const Process* a, const Process* b) {
            int result = 0;
            if (sort_ == L"Ad") {
                const auto left = theme::Lower(a->name), right = theme::Lower(b->name);
                result = left < right ? -1 : left > right ? 1 : 0;
            } else if (sort_ == L"PID") {
                result = a->pid < b->pid ? -1 : a->pid > b->pid ? 1 : 0;
            } else if (sort_ == L"RAM") {
                const auto left = a->memory.value_or(0), right = b->memory.value_or(0);
                result = left < right ? -1 : left > right ? 1 : 0;
            } else if (sort_ == L"GPU") {
                const auto left = a->gpu.value_or(-1.0), right = b->gpu.value_or(-1.0);
                result = left < right ? -1 : left > right ? 1 : 0;
            } else if (sort_ == L"Özel") {
                const auto left = a->privateBytes.value_or(0), right = b->privateBytes.value_or(0);
                result = left < right ? -1 : left > right ? 1 : 0;
            } else if (sort_ == L"GÇ") {
                const auto left = a->readRate.value_or(0) + a->writeRate.value_or(0);
                const auto right = b->readRate.value_or(0) + b->writeRate.value_or(0);
                result = left < right ? -1 : left > right ? 1 : 0;
            } else if (sort_ == L"İzlek") {
                result = a->threads < b->threads ? -1 : a->threads > b->threads ? 1 : 0;
            } else if (sort_ == L"Handle") {
                const auto left = a->handles.value_or(0), right = b->handles.value_or(0);
                result = left < right ? -1 : left > right ? 1 : 0;
            } else {
                const auto left = a->cpu.value_or(-1.0), right = b->cpu.value_or(-1.0);
                result = left < right ? -1 : left > right ? 1 : 0;
            }
            return ascending_ ? result < 0 : result > 0;
        };
        std::ranges::stable_sort(processes, compare);
    }
    const size_t max = detailed ? 40 : overviewProcessRows_;
    if (offset_ >= processes.size()) offset_ = processes.empty() ? 0 : (processes.size() - 1) / max * max;
    const size_t endIndex = std::min(processes.size(), offset_ + max);
    const size_t visible = endIndex > offset_ ? endIndex - offset_ : 0;
    for (size_t k = 0; k < visible; ++k) {
        auto& slot = tablePool_.Slot(k);
        if (!slot.built) {
            slot.built = true;
            slot.grid.ColumnDefinitions().Clear();
            if (detailed) {
                for (double w : {2.5, 0.65, 0.95, 1.25, 0.9, 1.1, 1.0, 0.65, 0.7}) slot.grid.ColumnDefinitions().Append(theme::Col(w));
            } else {
                for (double w : {2.9, 0.65, 0.95, 1.25, 0.9}) slot.grid.ColumnDefinitions().Append(theme::Col(w));
            }
            slot.grid.ColumnSpacing(6);
            slot.identity = Stack(true, 7);
            slot.iconTile = Border();
            slot.iconTile.Width(24);
            slot.iconTile.Height(24);
            slot.iconTile.CornerRadius({6, 6, 6, 6});
            slot.iconTile.Background(Brush(palette_.secondary));
            slot.letter = Text(L"?", 12, false, 650);
            slot.letter.HorizontalAlignment(HorizontalAlignment::Center);
            slot.letter.VerticalAlignment(VerticalAlignment::Center);
            slot.icon = Image();
            slot.icon.Width(17);
            slot.icon.Height(17);
            slot.icon.HorizontalAlignment(HorizontalAlignment::Center);
            slot.icon.VerticalAlignment(VerticalAlignment::Center);
            slot.iconTile.Child(slot.letter);
            slot.name = Text(L"", 13, false, 550);
            slot.name.VerticalAlignment(VerticalAlignment::Center);
            slot.identity.Children().Append(slot.iconTile);
            slot.identity.Children().Append(slot.name);
            slot.grid.Children().Append(slot.identity);
            const size_t cellCount = detailed ? 8 : 4;
            slot.cells.resize(cellCount);
            for (size_t i = 0; i < cellCount; ++i) {
                auto t = Text(L"", 13, false, i == 1 ? 650 : 400);
                t.VerticalAlignment(VerticalAlignment::Center);
                t.TextAlignment(TextAlignment::Right);
                if (i == 1) t.Foreground(Brush(palette_.cpu));
                if (i == 3) t.Foreground(Brush(palette_.gpu));
                Grid::SetColumn(t, static_cast<int>(i + 1));
                slot.grid.Children().Append(t);
                slot.cells[i].view = t;
            }
            RowSlot* raw = &slot;
            slot.border.IsTabStop(true);
            slot.border.UseSystemFocusVisuals(true);
            slot.border.Tapped([this, raw](auto&&, auto&&) {
                if (raw->tag.pid) OpenInspection(raw->tag.pid, raw->tag.created);
            });
            slot.border.KeyDown([this, raw](auto&&, x::Input::KeyRoutedEventArgs const& args) {
                const auto key = args.Key();
                if ((key == winrt::Windows::System::VirtualKey::Enter || key == winrt::Windows::System::VirtualKey::Space) && raw->tag.pid) {
                    args.Handled(true);
                    OpenInspection(raw->tag.pid, raw->tag.created);
                }
            });
            x::Automation::AutomationProperties::SetAutomationId(slot.border, hstring(L"ProcessRow"));
            MenuFlyout menu;
            auto addItem = [&](const wchar_t* label, std::function<void(RowSlot&)> action) {
                MenuFlyoutItem item;
                item.Text(hstring(Localizer::T(label)));
                item.Click([raw, action = std::move(action)](auto&&, auto&&) {
                    if (raw->tag.pid) action(*raw);
                });
                menu.Items().Append(item);
            };
            addItem(L"İşlem ayrıntısını aç", [this](RowSlot& s) { OpenInspection(s.tag.pid, s.tag.created); });
            addItem(L"Dosya konumunu aç", [this](RowSlot& s) {
                if (!s.tag.path.empty()) {
                    std::wstring args = L"/select,\"" + s.tag.path + L"\"";
                    ShellExecuteW(hwnd_, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
                } else if (status_) {
                    status_.Text(hstring(Localizer::T(L"Dosya yolu bilinmiyor")));
                }
            });
            addItem(L"Kare analizine gönder", [this](RowSlot& s) {
                frameTargetPid_ = s.tag.pid;
                frameTargetName_ = s.tag.name;
                Navigate(L"Kare analizi");
            });
            addItem(L"PID ve dosya yolunu kopyala", [this](RowSlot& s) { CopyRowPayload(s); });
            slot.menu = menu;
            slot.border.ContextFlyout(menu);
        }
        const Process& p = *processes[offset_ + k];
        slot.tag.pid = p.pid;
        slot.tag.created = p.created;
        slot.tag.name = p.name;
        slot.tag.path = p.path;
        const int parity = static_cast<int>((offset_ + k) % 2);
        if (slot.parity != parity) {
            slot.parity = parity;
            slot.border.Background(parity ? Brush(Color{dark_ ? uint8_t(50) : uint8_t(95), palette_.secondary.R, palette_.secondary.G, palette_.secondary.B})
                                          : Brush(Color{0, 0, 0, 0}));
        }
        auto source = ProcessIcon(p.path);
        const bool hasSource = source != nullptr;
        if (slot.previousIconPath != p.path || slot.iconShown != hasSource) {
            slot.previousIconPath = p.path;
            slot.iconShown = hasSource;
            slot.iconSource = source;
            if (source) {
                slot.icon.Source(source);
                slot.iconTile.Child(slot.icon);
            } else {
                slot.iconTile.Child(slot.letter);
            }
        }
        const std::wstring letter = p.name.empty() ? L"?" : p.name.substr(0, 1);
        if (!slot.hasLetter || slot.previousLetter != letter || slot.letterParity != parity) {
            slot.hasLetter = true;
            slot.previousLetter = letter;
            slot.letterParity = parity;
            slot.letter.Text(hstring(letter));
            slot.letter.Foreground(Brush(parity ? palette_.ram : palette_.accent));
        }
        TablePool::SetBlockText(slot.name, slot.previousName, slot.hasName, p.name);
        const std::wstring automation = p.name + L" (" + std::to_wstring(p.pid) + L")";
        if (slot.automationText != automation) {
            slot.automationText = automation;
            x::Automation::AutomationProperties::SetName(slot.border, hstring(automation));
        }
        TablePool::SetCellText(slot.cells[0], std::to_wstring(p.pid));
        TablePool::SetCellText(slot.cells[1], FormatMetric(p.cpu, L"%"));
        TablePool::SetCellText(slot.cells[2], p.memory ? FormatBytes(static_cast<double>(*p.memory)) : L"—");
        TablePool::SetCellText(slot.cells[3], FormatMetric(p.gpu, L"%"));
        if (detailed) {
            TablePool::SetCellText(slot.cells[4], p.privateBytes ? FormatBytes(static_cast<double>(*p.privateBytes)) : L"—");
            TablePool::SetCellText(slot.cells[5], FormatRate(p.readRate && p.writeRate ? Number(*p.readRate + *p.writeRate) : Number{}));
            TablePool::SetCellText(slot.cells[6], std::to_wstring(p.threads));
            TablePool::SetCellText(slot.cells[7], p.handles ? std::to_wstring(*p.handles) : L"—");
        }
    }
    tablePool_.ShowOnly(visible);
    if (pagination_) {
        const std::wstring range = std::to_wstring(processes.empty() ? 0 : offset_ + 1) + L"–" +
                                   std::to_wstring(std::min(offset_ + max, processes.size()));
        if (Localizer::Language() == L"en") {
            pagination_.Text(hstring(std::to_wstring(processes.size()) + L" processes · " + range));
        } else {
            pagination_.Text(hstring(std::to_wstring(processes.size()) + L" işlem · " + range));
        }
    }
}

void Dashboard::BuildConnections() {
    Header(L"Canlı bağlantılar", L"IPv4 ve IPv6 TCP/UDP uç noktaları, durum ve bağlantının sahibi süreç");
    FilterControls(false);
    table_ = Stack(false, 2);
    Grid header;
    for (double w : {1.1, 2.0, 2.0, 1.2, 1.8}) header.ColumnDefinitions().Append(theme::Col(w));
    header.ColumnSpacing(8);
    const wchar_t* labels[] = {L"Protokol", L"Yerel adres", L"Uzak adres", L"Durum", L"Süreç"};
    for (int i = 0; i < 5; ++i) {
        auto t = Text(labels[i], 11, true, 650);
        t.VerticalAlignment(VerticalAlignment::Center);
        t.TextAlignment(i == 4 ? TextAlignment::Right : TextAlignment::Left);
        Grid::SetColumn(t, i);
        header.Children().Append(t);
    }
    Border headerBorder;
    headerBorder.Child(header);
    headerBorder.Background(Brush(palette_.secondary));
    headerBorder.CornerRadius({6, 6, 6, 6});
    headerBorder.Padding({8, 5, 8, 5});
    table_.Children().Append(headerBorder);
    tablePool_.Reset(table_);
    body_.Children().Append(Card(table_, 10));
    auto row = Stack(true);
    row.Children().Append(Button(L"Önceki", [this] {
        offset_ = offset_ >= 40 ? offset_ - 40 : 0;
        UpdateTable();
    }));
    pagination_ = Text(L"", 13, true);
    pagination_.VerticalAlignment(VerticalAlignment::Center);
    row.Children().Append(pagination_);
    row.Children().Append(Button(L"Sonraki", [this] {
        offset_ += 40;
        UpdateTable();
    }));
    body_.Children().Append(row);
}

void Dashboard::UpdateConnectionsTable() {
    if (!snap_ || !tablePool_.Ready()) return;
    std::vector<const Connection*> rows;
    for (auto& item : snap_->connections) {
        const Process* owner = FindProcess(item.pid);
        if (theme::Match(item.local, filter_) || theme::Match(item.remote, filter_) || theme::Match(std::to_wstring(item.pid), filter_) ||
            theme::Match(item.protocol, filter_) || theme::Match(item.state, filter_) || (owner && theme::Match(owner->name, filter_))) {
            rows.push_back(&item);
        }
    }
    if (offset_ >= rows.size()) offset_ = rows.empty() ? 0 : (rows.size() - 1) / 40 * 40;
    const size_t endIndex = std::min(rows.size(), offset_ + static_cast<size_t>(40));
    const size_t visible = endIndex > offset_ ? endIndex - offset_ : 0;
    for (size_t k = 0; k < visible; ++k) {
        auto& slot = tablePool_.Slot(k);
        if (!slot.built) {
            slot.built = true;
            slot.grid.ColumnDefinitions().Clear();
            for (double w : {1.1, 2.0, 2.0, 1.2, 1.8}) slot.grid.ColumnDefinitions().Append(theme::Col(w));
            slot.grid.ColumnSpacing(8);
            slot.cells.resize(5);
            for (int i = 0; i < 5; ++i) {
                auto t = Text(L"", 12, false, i == 0 ? 600 : 400);
                t.VerticalAlignment(VerticalAlignment::Center);
                t.TextAlignment(i == 4 ? TextAlignment::Right : TextAlignment::Left);
                Grid::SetColumn(t, i);
                slot.grid.Children().Append(t);
                slot.cells[i].view = t;
            }
            slot.border.Padding({8, 5, 8, 5});
            slot.border.CornerRadius({6, 6, 6, 6});
            RowSlot* raw = &slot;
            slot.border.IsTabStop(true);
            slot.border.UseSystemFocusVisuals(true);
            slot.border.Tapped([this, raw](auto&&, auto&&) {
                if (raw->tag.created) OpenInspection(raw->tag.pid, raw->tag.created);
            });
            slot.border.KeyDown([this, raw](auto&&, x::Input::KeyRoutedEventArgs const& args) {
                const auto key = args.Key();
                if ((key == winrt::Windows::System::VirtualKey::Enter || key == winrt::Windows::System::VirtualKey::Space) && raw->tag.created) {
                    args.Handled(true);
                    OpenInspection(raw->tag.pid, raw->tag.created);
                }
            });
            x::Automation::AutomationProperties::SetAutomationId(slot.border, hstring(L"ConnectionRow"));
        }
        const Connection& r = *rows[offset_ + k];
        const Process* owner = FindProcess(r.pid);
        slot.tag.pid = r.pid;
        slot.tag.created = owner ? owner->created : 0;
        slot.tag.name = owner ? owner->name : std::wstring{};
        slot.tag.path = owner ? owner->path : std::wstring{};
        const int parity = static_cast<int>((offset_ + k) % 2);
        if (slot.parity != parity) {
            slot.parity = parity;
            slot.border.Background(parity ? Brush(Color{dark_ ? uint8_t(50) : uint8_t(95), palette_.secondary.R, palette_.secondary.G, palette_.secondary.B})
                                          : Brush(Color{0, 0, 0, 0}));
        }
        TablePool::SetCellText(slot.cells[0], r.protocol);
        TablePool::SetCellText(slot.cells[1], r.local);
        TablePool::SetCellText(slot.cells[2], r.remote);
        TablePool::SetCellText(slot.cells[3], r.state);
        const std::wstring processText = owner ? owner->name + L" (" + std::to_wstring(r.pid) + L")" : std::to_wstring(r.pid);
        TablePool::SetCellText(slot.cells[4], processText);
        const std::wstring automation = r.protocol + L" " + r.local + L" " + r.remote + L" " + r.state + L" " + processText;
        if (slot.automationText != automation) {
            slot.automationText = automation;
            x::Automation::AutomationProperties::SetName(slot.border, hstring(automation));
        }
    }
    tablePool_.ShowOnly(visible);
    if (pagination_) {
        if (Localizer::Language() == L"en") {
            pagination_.Text(hstring(std::to_wstring(rows.size()) + L" connectable endpoints"));
        } else {
            pagination_.Text(hstring(std::to_wstring(rows.size()) + L" bağlanabilir uç nokta"));
        }
    }
}

void Dashboard::BuildInspection() {
    Header(L"İşlem ayrıntısı · " + std::to_wstring(selectedPid_), L"Gerçek işlem zamanları, bellek, modüller ve izlekler");
    body_.Children().Append(Button(L"İşlemlere dön", [this] { Navigate(L"İşlemler"); }));
    table_ = Stack(false, 8);
    body_.Children().Append(table_);
}

void Dashboard::UpdateInspectionTable() {
    if (!table_) return;
    table_.Children().Clear();
    auto data = monitor_.Inspection();
    if (!data) {
        table_.Children().Append(Card(Text(L"İşlem ayrıntıları okunuyor", 14, true)));
        return;
    }
    for (auto& group : *data) AddFields(group);
}

} // namespace sysmon::ui
