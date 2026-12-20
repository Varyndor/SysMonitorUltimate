#pragma once
#include "../core/monitor.hpp"
#include <atomic>
#include <filesystem>
#include <memory>
namespace sysmon {
std::vector<Group> SummarizeFrameCsv(const std::filesystem::path& file,uint32_t target);
class FrameCapture {
public:
    ~FrameCapture();
    bool Start(uint32_t pid,uint64_t created,int seconds);
    void Cancel();
    void Stop();
    bool Running()const noexcept{return running_.load();}
    std::wstring Status()const;
    std::vector<Group> Summary()const;
private:
    mutable std::mutex mutex_;
    std::jthread worker_;
    std::atomic<bool> running_{false};
    std::wstring status_=L"Kare analizi hazır";
    std::vector<Group> result_;
    uint64_t runId_{};
    void Run(uint32_t pid,uint64_t created,int seconds,uint64_t runId,std::stop_token stop);
};
}
