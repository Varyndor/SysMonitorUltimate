#pragma once
#include "theme.hpp"
#include "../core/monitor.hpp"
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace sysmon::ui {

struct SeriesVisual {
    std::vector<x::Shapes::Polygon> fills;
    std::vector<x::Shapes::Polyline> lines;
    std::vector<x::Shapes::Ellipse> markers;
};

struct Chart {
    controls::Grid host{nullptr};
    controls::Canvas axes{nullptr};
    controls::Canvas canvas{nullptr};
    controls::Canvas overlay{nullptr};
    bool axesValid{false};
    double axesWidth{}, axesHeight{}, axesMax{};
    int axesSteps{}, axesSeconds{};
    std::wstring axesUnit;
    bool axesRate{}, axesDark{};
    x::Shapes::Line crosshair{nullptr};
    controls::Border tooltip{nullptr};
    controls::TextBlock tooltipText{nullptr};
    controls::TextBlock coldHint{nullptr};
    std::vector<std::pair<std::wstring, Color>> series;
    bool rate{false};
    bool spark{false};
    int seconds{60};
    std::wstring unit;
    std::set<std::wstring> hidden;
    std::vector<SeriesVisual> visuals;
};

struct ChartGeometry {
    double left{}, right{}, top{}, bottom{}, plotW{}, plotH{};
};

ChartGeometry MeasureChart(const Chart& chart, double width, double height);

} // namespace sysmon::ui
