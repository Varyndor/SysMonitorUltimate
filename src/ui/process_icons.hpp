#pragma once
#include <windows.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.Foundation.h>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace sysmon::ui {

using IconPixels = std::vector<uint8_t>;

std::shared_ptr<const IconPixels> ExtractProcessIconPixels(const std::wstring& path);
winrt::Microsoft::UI::Xaml::Media::ImageSource CreateIconBitmap(const IconPixels& pixels, int size = 16);
winrt::Microsoft::UI::Xaml::Media::ImageSource CreateHIconBitmap(HICON icon, int size);

// Background icon extractor with a real LRU cache (list + unordered_map).
class ProcessIconCache {
public:
    explicit ProcessIconCache(size_t capacity = 512);
    ~ProcessIconCache();
    ProcessIconCache(const ProcessIconCache&) = delete;
    ProcessIconCache& operator=(const ProcessIconCache&) = delete;

    std::shared_ptr<const IconPixels> Get(const std::wstring& path);
    bool Contains(const std::wstring& path);
    std::vector<std::pair<std::wstring, std::shared_ptr<const IconPixels>>> TakeReady();
    size_t Capacity() const noexcept { return capacity_; }

private:
    void Worker();
    void Complete(const std::wstring& path, std::shared_ptr<const IconPixels> pixels);

    size_t capacity_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stopping_{};
    std::list<std::pair<std::wstring, std::shared_ptr<const IconPixels>>> lru_;
    using LruList = std::list<std::pair<std::wstring, std::shared_ptr<const IconPixels>>>;
    std::unordered_map<std::wstring, LruList::iterator> index_;
    std::unordered_set<std::wstring> pending_, failed_;
    std::deque<std::wstring> queue_;
    std::vector<std::pair<std::wstring, std::shared_ptr<const IconPixels>>> ready_;
    std::jthread worker_;
};

} // namespace sysmon::ui
