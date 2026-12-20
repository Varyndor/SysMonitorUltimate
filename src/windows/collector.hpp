#pragma once
#include "../core/monitor.hpp"
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <map>
#include <vector>
#include <string>
namespace sysmon {
class Pdh {
public:
    Pdh();
    ~Pdh();
    Pdh(const Pdh&)=delete;
    Pdh& operator=(const Pdh&)=delete;
    struct PdhIssue { std::wstring alias, path; DWORD error{}; };
    void Add(std::wstring alias,std::wstring path);
    void AddOptional(std::wstring alias,std::wstring path);
    void Collect();
    Number Value(const std::wstring& alias) const;
    std::vector<std::pair<std::wstring,double>> Array(const std::wstring& alias) const;
    const std::vector<PdhIssue>& Issues() const noexcept { return issues_; }
    DWORD LastCollectError() const noexcept { return lastCollectError_; }
private:
    PDH_HQUERY query_{};
    std::map<std::wstring,PDH_HCOUNTER> counters_;
    bool collected_{};
    std::vector<PdhIssue> issues_;
    DWORD lastCollectError_{};
};
struct NetworkResult {
    Number down, up;
    std::vector<Reading> rows;
};
struct GpuAdapter { std::wstring name, key; uint64_t vram{}; };
class SystemCollector {
public:
    SystemCollector();
    Snapshot Collect(bool reset);
private:
    struct PreviousProcess {uint64_t created,cpu,read,write;bool hasIo;std::wstring path;};
    struct PreviousNetwork {uint64_t in,out;};
    Pdh pdh_;
    Clock::time_point before_{}, processBefore_{};
    uint64_t previousIdle_{}, previousTotal_{};
    bool baseline_{};
    bool firstPdhSample_{false};
    std::map<uint32_t,PreviousProcess> proc_;
    std::map<uint64_t,PreviousNetwork> net_;
    std::shared_ptr<const std::vector<Process>> lastProcesses_;
    std::shared_ptr<const std::vector<Connection>> lastConnections_;
    std::map<uint32_t,double> processGpu_;
    std::map<uint32_t,std::pair<Number,Number>> processNet_;
    struct TcpFlowState { uint64_t in{}, out{}; };
    std::map<std::string,TcpFlowState> tcpFlows_;
    Clock::time_point tcpBefore_{};
    std::vector<GpuAdapter> adapters_;
    Clock::time_point adaptersAt_{};
    uint64_t serial_{};
    void Cpu(Snapshot&,double);
    void Memory(Snapshot&);
    void Gpu(Snapshot&);
    void RefreshAdapters();
    void Disk(Snapshot&);
    void Network(Snapshot&,double);
    void SampleProcessNetwork(double seconds);
    void Processes(Snapshot&);
};
}
