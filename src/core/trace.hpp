#pragma once
#include <windows.h>
#include <evntrace.h>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "monitor.hpp"
namespace sysmon {
class TraceSession {
public:
    TraceSession()=default;
    ~TraceSession();
    bool Start();
    void Stop();
    void Shutdown();
    bool Active()const;
    std::wstring Status()const;
    std::vector<Group> Summary()const;
private:
    mutable std::mutex mutex_;
    TRACEHANDLE handle_{};
    bool analyzing_=false;
    std::wstring session_,status_=L"Tanılama oturumu hazır";
    std::filesystem::path file_;
    std::vector<Group> summary_;
    std::jthread analyzer_;
};
}

