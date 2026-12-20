#pragma once
#include "monitor.hpp"
#include <filesystem>
#include <winsqlite/winsqlite3.h>
namespace sysmon {
std::filesystem::path DataPath();
std::wstring HistoryMetricKey(const Reading& reading);
class HistoryWriter {
public:
    HistoryWriter();
    ~HistoryWriter();
    void Record(const Snapshot& s);
    bool Clear();
    std::map<std::wstring,std::vector<Point>> Restored(int seconds=900,std::wstring_view detail={}) const;
    std::wstring Status()const{return status_;}
private:
    sqlite3* db_{};
    sqlite3_stmt* statement_{};
    sqlite3_stmt* rollup_{};
    sqlite3_stmt* hourly_{};
    std::wstring status_;
    uint64_t count_{};
    std::map<std::wstring,double> lastSensorSample_;
};
bool ExportSnapshot(const Snapshot&,const Inventory&,std::filesystem::path&);
bool ExportReport(const Snapshot&,const Inventory&,std::wstring_view format,std::filesystem::path&);
}



