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
    void Add(std::wstring alias,std::wstring path);
    void Collect();
    Number Value(const std::wstring& alias) const;
    std::vector<std::pair<std::wstring,double>> Array(const std::wstring& alias) const;
private:
    PDH_HQUERY query_{};
    std::map<std::wstring,PDH_HCOUNTER> counters_;
    bool collected_{};
};
struct NetworkResult {
    Number down, up;
    std::vector<Reading> rows;
};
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
    std::map<uint32_t,PreviousProcess> proc_;
    std::map<uint64_t,PreviousNetwork> net_;
    std::vector<Process> lastProcesses_;
    std::vector<Connection> lastConnections_;
    uint64_t serial_{};
    void Cpu(Snapshot&,double);
    void Memory(Snapshot&);
    void Gpu(Snapshot&);
    void Disk(Snapshot&);
    void Network(Snapshot&,double);
    void Processes(Snapshot&);
};
}


