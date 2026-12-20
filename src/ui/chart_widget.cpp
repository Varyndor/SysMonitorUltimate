#include "dashboard.hpp"
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.System.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace sysmon::ui {
using namespace winrt;
using namespace x;
using namespace controls;
namespace shapes = x::Shapes;
namespace Input = winrt::Microsoft::UI::Xaml::Input;

ChartGeometry MeasureChart(const Chart& chart, double width, double height) {
    ChartGeometry g;
    g.right = chart.spark ? 3 : 10;
    g.top = chart.spark ? 3 : 8;
    g.bottom = chart.spark ? 3 : 23;
    g.left = chart.spark ? 1 : ((chart.rate || !chart.unit.empty()) ? 70 : 43);
    g.plotW = width - g.left - g.right;
    g.plotH = height - g.top - g.bottom;
    return g;
}

Border Dashboard::ChartCard(std::wstring_view label, std::vector<std::pair<std::wstring, Color>> series, bool rate,
                            double height, bool timelineControls, std::wstring_view unit) {
    auto section = Stack(false, 6);
    Grid host;
    host.Height(height);
    host.HorizontalAlignment(HorizontalAlignment::Stretch);
    x::Automation::AutomationProperties::SetName(host, hstring(Localizer::T(label) + L" " + Localizer::T(L"grafiği")));
    Canvas axes;
    axes.HorizontalAlignment(HorizontalAlignment::Stretch);
    axes.VerticalAlignment(VerticalAlignment::Stretch);
    host.Children().Append(axes);
    Canvas canvas;
    canvas.HorizontalAlignment(HorizontalAlignment::Stretch);
    canvas.VerticalAlignment(VerticalAlignment::Stretch);
    host.Children().Append(canvas);

    Canvas overlay;
    overlay.HorizontalAlignment(HorizontalAlignment::Stretch);
    overlay.VerticalAlignment(VerticalAlignment::Stretch);
    overlay.Background(Brush(Color{0, 0, 0, 0}));
    shapes::Line crosshair;
    crosshair.Stroke(Brush(palette_.muted));
    crosshair.StrokeThickness(1);
    crosshair.IsHitTestVisible(false);
    crosshair.Visibility(Visibility::Collapsed);
    overlay.Children().Append(crosshair);
    Border tooltip;
    tooltip.Background(Brush(dark_ ? palette_.secondary : palette_.surface));
    tooltip.BorderBrush(Brush(palette_.edge));
    tooltip.BorderThickness(theme::Pad(1));
    tooltip.CornerRadius({6, 6, 6, 6});
    tooltip.Padding({8, 5, 8, 5});
    tooltip.MaxWidth(240);
    tooltip.IsHitTestVisible(false);
    tooltip.Visibility(Visibility::Collapsed);
    TextBlock tooltipText;
    tooltipText.FontSize(11);
    tooltipText.Foreground(Brush(palette_.fg));
    tooltip.Child(tooltipText);
    overlay.Children().Append(tooltip);
    TextBlock coldHint;
    coldHint.FontSize(10);
    coldHint.Foreground(Brush(palette_.muted));
    coldHint.TextAlignment(TextAlignment::Right);
    coldHint.Width(190);
    coldHint.IsHitTestVisible(false);
    coldHint.Visibility(Visibility::Collapsed);
    overlay.Children().Append(coldHint);
    host.Children().Append(overlay);
    section.Children().Append(host);

    auto head = Grid();
    head.ColumnDefinitions().Append(theme::Col(1));
    head.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
    head.Children().Append(Text(label, 17, false, 650));
    auto legend = Stack(true, 10);
    legend.VerticalAlignment(VerticalAlignment::Center);
    for (auto const& [key, color] : series) {
        auto item = Stack(true, 4);
        auto point = shapes::Ellipse();
        point.Width(7);
        point.Height(7);
        point.Fill(Brush(color));
        point.VerticalAlignment(VerticalAlignment::Center);
        item.Children().Append(point);
        auto t = Text(key, 12, true, 500);
        t.VerticalAlignment(VerticalAlignment::Center);
        item.Children().Append(t);
        const std::wstring keyCopy = key;
        auto toggle = [this, canvas, keyCopy, item] {
            for (auto& chart : charts_) {
                if (chart.canvas == canvas) {
                    ToggleSeries(chart, keyCopy);
                    if (chart.hidden.contains(keyCopy)) {
                        item.Opacity(0.35);
                    } else {
                        item.Opacity(1.0);
                    }
                    break;
                }
            }
        };
        item.IsTabStop(true);
        item.Tapped([toggle](auto&&, auto&&) { toggle(); });
        item.KeyDown([toggle](auto&&, x::Input::KeyRoutedEventArgs const& args) {
            const auto key = args.Key();
            if (key == winrt::Windows::System::VirtualKey::Enter || key == winrt::Windows::System::VirtualKey::Space) {
                args.Handled(true);
                toggle();
            }
        });
        legend.Children().Append(item);
    }
    head.Children().Append(legend);
    Grid::SetColumn(legend, 1);
    section.Children().InsertAt(0, head);

    if (timelineControls) {
        auto bar = Grid();
        bar.ColumnDefinitions().Append(theme::Col(1));
        bar.ColumnDefinitions().Append(theme::Col(1, GridUnitType::Auto));
        auto caption = Text(L"Kaynak kullanımı · %", 12, true);
        caption.VerticalAlignment(VerticalAlignment::Center);
        bar.Children().Append(caption);
        auto range = Stack(true, 4);
        for (int seconds : {30, 60, 300}) {
            auto b = Button(seconds == 300 ? L"5 dk" : std::to_wstring(seconds) + L" sn",
                            [this, seconds] {
                                overviewSeconds_ = seconds;
                                monitor_->SetHistoryWindow(std::max(900, seconds));
                                BuildPage();
                            },
                            seconds == overviewSeconds_);
            b.FontSize(11);
            b.Padding({8, 4, 8, 4});
            b.MinHeight(23);
            range.Children().Append(b);
        }
        Grid::SetColumn(range, 1);
        bar.Children().Append(range);
        section.Children().InsertAt(1, bar);
    }

    Chart chart;
    chart.host = host;
    chart.axes = axes;
    chart.canvas = canvas;
    chart.overlay = overlay;
    chart.crosshair = crosshair;
    chart.tooltip = tooltip;
    chart.tooltipText = tooltipText;
    chart.coldHint = coldHint;
    chart.series = std::move(series);
    chart.rate = rate;
    chart.spark = false;
    chart.seconds = timelineControls || page_ != L"Geçmiş" ? overviewSeconds_ : seconds_;
    chart.unit = std::wstring(unit);
    charts_.push_back(std::move(chart));

    canvas.SizeChanged([this](auto&& sender, auto&&) {
        auto canvas = sender.template as<Canvas>();
        if (!snap_) return;
        if (const auto queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread()) {
            queue.TryEnqueue([this, canvas] {
                if (!snap_) return;
                for (auto& chart : charts_) {
                    if (chart.canvas == canvas) {
                        Draw(chart, *snap_);
                        break;
                    }
                }
            });
        }
    });
    overlay.PointerMoved([this](auto&& sender, Input::PointerRoutedEventArgs const& args) {
        auto overlay = sender.template as<Canvas>();
        const auto point = args.GetCurrentPoint(overlay).Position();
        if (auto* chart = FindChartByOverlay(overlay)) {
            UpdateChartHover(*chart, point.X);
        }
    });
    overlay.PointerExited([this](auto&& sender, auto&&) {
        auto overlay = sender.template as<Canvas>();
        if (auto* chart = FindChartByOverlay(overlay)) {
            HideChartHover(*chart);
        }
    });
    return Card(section, 12);
}

void Dashboard::AddChart(std::wstring_view label, std::vector<std::pair<std::wstring, Color>> series, bool rate,
                         double height) {
    body_.Children().Append(ChartCard(label, std::move(series), rate, height));
}

void Dashboard::Draw(Chart& chart, const Snapshot& snapshot) {
    auto& canvas = chart.canvas;
    double width = canvas.ActualWidth(), height = canvas.ActualHeight();
    if (width < 32 || height < 20) return;
    const ChartGeometry g = MeasureChart(chart, width, height);
    const double left = g.left, right = g.right, top = g.top, plotW = g.plotW, plotH = g.plotH;
    if (plotW < 1 || plotH < 1) return;
    const double end = snapshot.time, start = end - chart.seconds;
    const bool flexible = chart.rate || (!chart.unit.empty() && chart.unit != L"%");
    double peak = flexible ? 0.0 : 100.0;
    if (flexible) {
        for (auto const& [name, color] : chart.series) {
            if (chart.hidden.contains(name)) continue;
            auto it = snapshot.history.find(name);
            if (it == snapshot.history.end()) continue;
            for (auto& p : it->second) {
                if (p.time >= start && p.time <= end && p.value) peak = std::max(peak, *p.value);
            }
        }
    }
    const bool binary = chart.rate || chart.unit == L"B";
    const AxisScale scale = ComputeNiceScale(peak, binary);
    const double max = scale.max > 0 ? scale.max : 1.0;
    const int steps = std::max(1, scale.steps);
    if (!chart.spark && chart.axes) {
        const bool needsAxes = !chart.axesValid || std::abs(chart.axesWidth - width) > 0.5 || std::abs(chart.axesHeight - height) > 0.5 ||
                               chart.axesMax != max || chart.axesSteps != steps || chart.axesSeconds != chart.seconds || chart.axesUnit != chart.unit ||
                               chart.axesRate != chart.rate || chart.axesDark != dark_;
        if (needsAxes) {
            chart.axes.Children().Clear();
            for (int i = 0; i <= steps; ++i) {
                double y = top + plotH * i / static_cast<double>(steps);
                shapes::Line line;
                line.X1(left);
                line.X2(width - right);
                line.Y1(y);
                line.Y2(y);
                line.Stroke(Brush(palette_.edge));
                line.StrokeThickness(1);
                chart.axes.Children().Append(line);
                const double value = max * (steps - i) / static_cast<double>(steps);
                auto text = chart.rate ? FormatRate(value)
                                       : flexible ? FormatMetric(value, chart.unit)
                                                  : FormatNumber(value, 0) + L"%";
                auto t = Text(text, 11, true);
                Canvas::SetLeft(t, 0);
                Canvas::SetTop(t, y - 6);
                chart.axes.Children().Append(t);
            }
            for (int i = 0; i <= 4; ++i) {
                double px = left + plotW * i / 4.0;
                shapes::Line line;
                line.X1(px);
                line.X2(px);
                line.Y1(top);
                line.Y2(top + plotH);
                line.Stroke(Brush(Color{dark_ ? uint8_t(85) : uint8_t(125), palette_.edge.R, palette_.edge.G, palette_.edge.B}));
                line.StrokeThickness(1);
                chart.axes.Children().Append(line);
                int delta = chart.seconds * (4 - i) / 4;
                std::wstring label;
                if (i == 4) label = Localizer::T(L"Şimdi");
                else if (delta >= 86400) label = L"-" + std::to_wstring(delta / 86400) + Localizer::T(L"g");
                else if (delta >= 3600) label = L"-" + std::to_wstring(delta / 3600) + Localizer::T(L"sa");
                else if (delta >= 60) label = L"-" + std::to_wstring(delta / 60) + Localizer::T(L"dk");
                else label = L"-" + std::to_wstring(delta) + Localizer::T(L"sn");
                auto t = Text(label, 11, true);
                Canvas::SetLeft(t, std::min(px, width - 38));
                Canvas::SetTop(t, height - 18);
                chart.axes.Children().Append(t);
            }
            chart.axesValid = true;
            chart.axesWidth = width;
            chart.axesHeight = height;
            chart.axesMax = max;
            chart.axesSteps = steps;
            chart.axesSeconds = chart.seconds;
            chart.axesUnit = chart.unit;
            chart.axesRate = chart.rate;
            chart.axesDark = dark_;
        }
    }
    bool haveEarliest = false;
    double earliest = end;
    if (!chart.spark) {
        for (auto const& [name, color] : chart.series) {
            if (chart.hidden.contains(name)) continue;
            auto it = snapshot.history.find(name);
            if (it == snapshot.history.end()) continue;
            for (auto& p : it->second) {
                if (p.time >= start && p.time <= end && p.value) {
                    earliest = std::min(earliest, p.time);
                    haveEarliest = true;
                }
            }
        }
    }
    if (chart.visuals.size() != chart.series.size()) chart.visuals.resize(chart.series.size());
    for (size_t seriesIndex = 0; seriesIndex < chart.series.size(); ++seriesIndex) {
        const auto& [name, color] = chart.series[seriesIndex];
        auto& visual = chart.visuals[seriesIndex];
        auto hideSegment = [&](size_t segment) {
            if (segment < visual.fills.size()) visual.fills[segment].Visibility(Visibility::Collapsed);
            if (segment < visual.lines.size()) visual.lines[segment].Visibility(Visibility::Collapsed);
            if (segment < visual.markers.size()) visual.markers[segment].Visibility(Visibility::Collapsed);
        };
        auto hideAll = [&] {
            for (size_t segment = 0; segment < visual.fills.size(); ++segment) hideSegment(segment);
        };
        auto trimSegments = [&](size_t keep) {
            while (visual.fills.size() > keep) {
                canvas.Children().RemoveAtEnd();
                canvas.Children().RemoveAtEnd();
                canvas.Children().RemoveAtEnd();
                visual.fills.pop_back();
                visual.lines.pop_back();
                visual.markers.pop_back();
            }
        };
        if (chart.hidden.contains(name)) {
            hideAll();
            trimSegments(0);
            continue;
        }
        auto it = snapshot.history.find(name);
        if (it == snapshot.history.end()) {
            hideAll();
            trimSegments(0);
            continue;
        }
        auto ensureSegment = [&](size_t segment) {
            while (visual.fills.size() <= segment) {
                shapes::Polygon fill;
                auto gradient = media::LinearGradientBrush();
                gradient.StartPoint({0, 0});
                gradient.EndPoint({0, 1});
                media::GradientStop first;
                first.Color(Color{chart.spark ? uint8_t(65) : uint8_t(43), color.R, color.G, color.B});
                first.Offset(0.0);
                gradient.GradientStops().Append(first);
                media::GradientStop last;
                last.Color(Color{0, color.R, color.G, color.B});
                last.Offset(1.0);
                gradient.GradientStops().Append(last);
                fill.Fill(gradient);
                fill.Visibility(Visibility::Collapsed);
                canvas.Children().Append(fill);
                shapes::Polyline line;
                line.Stroke(Brush(color));
                line.StrokeThickness(chart.spark ? 1.7 : 2.15);
                line.StrokeLineJoin(media::PenLineJoin::Round);
                line.Visibility(Visibility::Collapsed);
                canvas.Children().Append(line);
                shapes::Ellipse marker;
                marker.Width(chart.spark ? 5 : 6);
                marker.Height(chart.spark ? 5 : 6);
                marker.Fill(Brush(color));
                marker.Visibility(Visibility::Collapsed);
                canvas.Children().Append(marker);
                visual.fills.push_back(fill);
                visual.lines.push_back(line);
                visual.markers.push_back(marker);
            }
        };
        std::vector<winrt::Windows::Foundation::Point> points;
        size_t segment = 0;
        auto flush = [&] {
            if (points.empty()) return;
            ensureSegment(segment);
            auto& fill = visual.fills[segment];
            auto& line = visual.lines[segment];
            auto& marker = visual.markers[segment];
            if (points.size() > 1) {
                auto fillPoints = fill.Points();
                fillPoints.Clear();
                fillPoints.Append({points.front().X, static_cast<float>(top + plotH)});
                for (auto p : points) fillPoints.Append(p);
                fillPoints.Append({points.back().X, static_cast<float>(top + plotH)});
                fill.Visibility(Visibility::Visible);
                auto linePoints = line.Points();
                linePoints.Clear();
                for (auto p : points) linePoints.Append(p);
                line.Visibility(Visibility::Visible);
            } else {
                fill.Visibility(Visibility::Collapsed);
                line.Visibility(Visibility::Collapsed);
            }
            auto p = points.back();
            Canvas::SetLeft(marker, p.X - marker.Width() / 2);
            Canvas::SetTop(marker, p.Y - marker.Height() / 2);
            marker.Visibility(Visibility::Visible);
            points.clear();
            ++segment;
        };
        for (const auto& p : ReduceSeries(it->second, start, end, static_cast<size_t>(std::max(1.0, plotW)))) {
            if (!p.value) {
                flush();
                continue;
            }
            const float px = static_cast<float>(left + (p.time - start) / chart.seconds * plotW);
            const float py = static_cast<float>(top + plotH * (1.0 - std::clamp(*p.value / max, 0.0, 1.0)));
            points.push_back({px, py});
        }
        flush();
        trimSegments(segment);
    }
    if (chart.coldHint) {
        const double coverage = haveEarliest ? std::max(0.0, end - earliest) : 0.0;
        const bool show = !chart.spark && chart.seconds >= 30 && coverage < chart.seconds * 0.85;
        chart.coldHint.Visibility(show ? Visibility::Visible : Visibility::Collapsed);
        if (show) {
            chart.coldHint.Text(hstring(Localizer::T(L"Veri toplanıyor") + L" · " + std::to_wstring(static_cast<int>(coverage)) + L" " +
                                       Localizer::T(L"sn")));
            Canvas::SetLeft(chart.coldHint, width - right - 190);
            Canvas::SetTop(chart.coldHint, top + 2);
        }
    }
}

Chart* Dashboard::FindChartByOverlay(controls::Canvas const& overlay) {
    for (auto& chart : charts_) {
        if (chart.overlay == overlay) return &chart;
    }
    return nullptr;
}

void Dashboard::UpdateChartHover(Chart& chart, double pointerX) {
    if (!snap_ || !chart.overlay || !chart.crosshair || !chart.tooltip || !chart.tooltipText) return;
    const double width = chart.overlay.ActualWidth(), height = chart.overlay.ActualHeight();
    if (width < 32 || height < 20) return;
    const ChartGeometry g = MeasureChart(chart, width, height);
    if (g.plotW < 1 || g.plotH < 1) return;
    const double px = std::clamp(pointerX, g.left, g.left + g.plotW);
    const double end = snap_->time, start = end - chart.seconds;
    const double target = start + (px - g.left) / g.plotW * chart.seconds;
    std::wstring text = L"-" + std::to_wstring(static_cast<int>(std::max(0.0, static_cast<double>(std::llround(end - target))))) + L" " +
                        Localizer::T(L"sn");
    bool found = false;
    for (auto const& [name, color] : chart.series) {
        if (chart.hidden.contains(name)) continue;
        auto history = snap_->history.find(name);
        if (history == snap_->history.end()) continue;
        const auto& points = history->second;
        bool have = false;
        double bestValue = 0.0;
        double bestDelta = 1e18;
        auto consider = [&](const Point& p) {
            if (!p.value || p.time < start || p.time > end) return;
            const double delta = std::abs(p.time - target);
            if (!have || delta < bestDelta) {
                bestDelta = delta;
                bestValue = *p.value;
                have = true;
            }
        };
        const auto lower = std::lower_bound(points.begin(), points.end(), target,
                                            [](const Point& p, double value) { return p.time < value; });
        for (auto right = lower; right != points.end() && right->time <= end; ++right) {
            if (right->value && right->time >= start) {
                consider(*right);
                break;
            }
            if (have && right->time - target > bestDelta) break;
        }
        for (auto left = lower; left != points.begin();) {
            --left;
            if (left->time < start) break;
            if (left->value) {
                consider(*left);
                break;
            }
            if (have && target - left->time > bestDelta) break;
        }
        if (!have) continue;
        found = true;
        const std::wstring valueText = chart.rate ? FormatRate(bestValue)
                                                  : !chart.unit.empty() ? FormatMetric(bestValue, chart.unit)
                                                                         : FormatMetric(bestValue, L"%");
        text += L"\n" + Localizer::T(name) + L"  " + valueText;
    }
    if (!found) {
        HideChartHover(chart);
        return;
    }
    chart.tooltipText.Text(hstring(text));
    const double tooltipWidth = 175.0;
    const double left = std::clamp(px + 12 > width - tooltipWidth ? px - 12 - tooltipWidth : px + 12, 0.0, std::max(0.0, width - tooltipWidth));
    Canvas::SetLeft(chart.tooltip, left);
    Canvas::SetTop(chart.tooltip, g.top + 6);
    chart.crosshair.X1(px);
    chart.crosshair.X2(px);
    chart.crosshair.Y1(g.top);
    chart.crosshair.Y2(g.top + g.plotH);
    chart.crosshair.Visibility(Visibility::Visible);
    chart.tooltip.Visibility(Visibility::Visible);
}

void Dashboard::HideChartHover(Chart& chart) {
    if (chart.crosshair) chart.crosshair.Visibility(Visibility::Collapsed);
    if (chart.tooltip) chart.tooltip.Visibility(Visibility::Collapsed);
}

void Dashboard::ToggleSeries(Chart& chart, std::wstring const& key) {
    if (chart.hidden.contains(key)) {
        chart.hidden.erase(key);
    } else {
        chart.hidden.insert(key);
    }
    HideChartHover(chart);
    if (snap_) Draw(chart, *snap_);
}

} // namespace sysmon::ui
