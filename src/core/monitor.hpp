#pragma once
#include <chrono>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <condition_variable>
#include <span>
namespace sysmon {
using Clock = std::chrono::steady_clock;
using Number = std::optional<double>;
struct Reading {
    std::wstring label;
    std::wstring unit;
    Number value;
    std::wstring source;
    std::wstring entity;
    double sampledAt{};
};
inline std::wstring ReadingKey(const Reading& r){
    return r.entity+L" · "+r.label;
}
struct AlertEvent {std::wstring metric, status, time;double value{}, threshold{};};
struct SensorStats { double minimum{}, maximum{}, sum{}; uint64_t count{}; };
struct Point {
    double time;
    Number value;
};
struct Process {
    uint32_t pid{}, parent{};
    uint64_t created{};
    std::wstring name, path;
    Number cpu, gpu, readRate, writeRate, netIn, netOut;
    std::optional<uint64_t> memory, privateBytes;
    uint32_t threads{};std::optional<uint32_t> handles;
};
struct Connection { std::wstring protocol, local, remote, state; uint32_t pid{}; };
struct Group {
    std::wstring name;
    std::vector<std::pair<std::wstring,std::wstring>> fields;
};
struct Snapshot {
    uint64_t serial{};
    uint64_t historyRevision{};
    double time{};
    uint64_t uptime{};
    double reportMs{};
    uint64_t ramTotal{}, ramAvailable{}, commitTotal{}, commitLimit{}, cache{}, kernelPaged{}, kernelNonpaged{};
    Number cpu, ram, gpu, disk, download, upload, read, write;
    std::vector<Reading> readings;
    std::shared_ptr<const std::vector<Process>> processes;
    std::shared_ptr<const std::vector<Connection>> connections;
    std::map<std::wstring,std::vector<Point>> history;
    std::map<std::wstring,SensorStats> sensorStats;
    std::vector<AlertEvent> alerts;
    std::wstring error;
    std::vector<std::wstring> providerIssues;
    std::wstring primaryNetwork;
    Number primaryNetworkMbps;
};
struct Inventory {
    std::map<std::wstring,std::vector<Group>> pages;
    bool ready{};
};
struct ProviderStatus {
    std::wstring name, detail;
};
struct AxisScale {
    double max{1.0};
    int steps{4};
};
struct AlertTracker {
    std::map<std::wstring, double> exceededSince;
    std::map<std::wstring, bool> active;
};
AxisScale ComputeNiceScale(double peak, bool binaryBytes = false) noexcept;
void EvaluateAlerts(
    AlertTracker& tracker,
    std::span<const std::pair<const wchar_t*, Number>> samples,
    const std::map<std::wstring, double>& thresholds,
    double timestamp,
    std::wstring_view timeText,
    std::vector<AlertEvent>& log);
Number MaxReadingValue(const Snapshot& snapshot,std::wstring_view label,std::wstring_view entity={},std::wstring_view unit={});
std::vector<Point> ReduceSeries(const std::vector<Point>& points,double start,double end,size_t pixels);
Number DeltaRate(uint64_t now, uint64_t before, double seconds) noexcept;
Number CpuPercent(uint64_t now, uint64_t before, double seconds, unsigned logical) noexcept;
struct GpuEngine {
    std::wstring key, adapter, kind;
    uint32_t pid{};
    double usage{};
};
std::optional<GpuEngine> ParseGpuEngine(std::wstring_view name, double value);
std::map<std::wstring,double> AggregateGpu(const std::vector<GpuEngine>& engines);
std::map<uint32_t,double> AggregateProcessGpu(const std::vector<GpuEngine>& engines);
std::wstring FormatNumber(double value, int precision=1);
std::wstring FormatBytes(double value);
std::wstring FormatRate(Number value);
std::wstring FormatMetric(Number value, std::wstring_view unit);
std::wstring FormatDuration(uint64_t seconds);
std::wstring FormatTime();
Inventory DiscoverInventory(std::stop_token stop, int eventLimit = 60);
std::vector<Reading> DiscoverStorageSensors(std::stop_token stop);
std::vector<Group> InspectProcess(uint32_t pid,uint64_t creation,std::stop_token stop);
class Monitor {
public:
    Monitor();
    ~Monitor();
    void Stop();
    Monitor(const Monitor&) = delete;
    Monitor& operator=(const Monitor&) = delete;
    std::shared_ptr<const Snapshot> Latest() const;
    std::shared_ptr<const Inventory> Hardware() const;
    void SetInterval(int milliseconds);
    int Interval() const;
    void SetPaused(bool paused);
    bool Paused() const;
    bool InventoryRefreshing() const;
    void ResetBaselines();
    void RefreshInventory();
    void RequestEvents(int limit);
    void ClearHistory();
    std::optional<bool> HistoryClearResult() const;
    void ResetHistory();
    void SetHistoryWindow(int seconds);
    void SetHistoryMetric(std::wstring key);
    void SetThreshold(std::wstring metric,double value);
    double Threshold(std::wstring_view metric) const;
    void RequestInspection(uint32_t pid,uint64_t created);
    std::shared_ptr<const std::vector<Group>> Inspection() const;
private:
    void Run(std::stop_token stop);
    void Scan(std::stop_token stop);
    void Inspect(std::stop_token stop);
    void ReadCpuSensors(std::stop_token stop);
    mutable std::mutex mutex_;
    std::condition_variable_any cv_;
    std::shared_ptr<const Snapshot> latest_;
    std::shared_ptr<const Inventory> inventory_;
    int interval_=1000;
    bool paused_=false;
    bool inventoryRequested_=true;
    bool inventoryRefreshing_{false};
    bool resetBaselines_{false};
    bool resetHistory_=false;
    bool historyDirty_=false;
    bool clearHistory_=false;
    std::optional<bool> historyClearResult_;
    int eventLimit_=60;
    int historyWindow_=900;
    std::wstring historyMetric_;
    std::map<std::wstring,double> thresholds_{{L"CPU",90},{L"RAM",90},{L"Disk",95}};
    std::vector<Reading> storageSensors_;
    std::vector<Reading> cpuSensors_;
    std::optional<std::pair<uint32_t,uint64_t>> inspectRequest_;
    std::shared_ptr<const std::vector<Group>> inspection_;
    uint64_t generation_{};
    std::jthread worker_;
    std::jthread inventoryWorker_;
    std::jthread inspector_;
    std::jthread cpuSensorWorker_;
};
}







