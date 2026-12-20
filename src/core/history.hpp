#pragma once
#include "monitor.hpp"
#include <filesystem>
#include <unordered_map>
#include <winsqlite/winsqlite3.h>
namespace sysmon {
std::filesystem::path DataPath();
std::wstring HistoryMetricKey(const Reading& reading);
void PruneOldFiles(const std::filesystem::path& directory,size_t keepNewest,uint64_t maxTotalBytes);
class HistoryWriter {
public:
    HistoryWriter();
    ~HistoryWriter();
    HistoryWriter(const HistoryWriter&)=delete;
    HistoryWriter& operator=(const HistoryWriter&)=delete;
    void Record(const Snapshot& s);
    bool Clear();
    std::map<std::wstring,std::vector<Point>> Restored(int seconds=900,std::wstring_view detail={}) const;
    std::wstring Status()const{return status_;}
private:
    sqlite3* db_{};
    sqlite3_stmt* statement_{};
    sqlite3_stmt* rollup_{};
    sqlite3_stmt* hourly_{};
    sqlite3_stmt* metricId_{};
    sqlite3_stmt* metricInsert_{};
    std::wstring status_;
    uint64_t count_{};
    std::unordered_map<std::wstring,double> lastSensorSample_;
    std::unordered_map<std::wstring,int64_t> metricIds_;
};
bool ExportSnapshot(const Snapshot&,const Inventory&,std::filesystem::path&);
bool ExportReport(const Snapshot&,const Inventory&,std::wstring_view format,std::filesystem::path&);
}
