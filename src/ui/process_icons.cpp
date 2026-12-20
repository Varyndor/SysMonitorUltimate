#include "process_icons.hpp"
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <robuffer.h>
#include <winrt/Windows.Storage.Streams.h>
#include <cstring>

namespace sysmon::ui {
using namespace winrt;

std::shared_ptr<const IconPixels> ExtractProcessIconPixels(const std::wstring& path) {
    constexpr int size = 16;
    if (path.size() < 3 || path[1] != L':') {
        return nullptr;
    }
    const wchar_t root[] = {path[0], L':', L'\\', L'\0'};
    if (GetDriveTypeW(root) != DRIVE_FIXED) {
        return nullptr;
    }
    SHFILEINFOW info{};
    if (!SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_SMALLICON) || !info.hIcon) {
        return nullptr;
    }
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP dib = dc ? CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    auto result = std::make_shared<IconPixels>();
    if (dc && dib && bits) {
        HGDIOBJ previous = SelectObject(dc, dib);
        ZeroMemory(bits, static_cast<size_t>(size * size * 4));
        if (DrawIconEx(dc, 0, 0, info.hIcon, size, size, 0, nullptr, DI_NORMAL)) {
            auto* pixels = static_cast<uint8_t*>(bits);
            bool alpha = false;
            for (int i = 0; i < size * size; ++i) {
                alpha |= pixels[i * 4 + 3] != 0;
            }
            if (!alpha) {
                for (int i = 0; i < size * size; ++i) {
                    auto* pixel = pixels + i * 4;
                    if (pixel[0] || pixel[1] || pixel[2]) {
                        pixel[3] = 255;
                    }
                }
            }
            result->assign(pixels, pixels + size * size * 4);
        }
        SelectObject(dc, previous);
    }
    if (dib) {
        DeleteObject(dib);
    }
    if (dc) {
        DeleteDC(dc);
    }
    DestroyIcon(info.hIcon);
    return result->empty() ? nullptr : std::shared_ptr<const IconPixels>(std::move(result));
}

winrt::Microsoft::UI::Xaml::Media::ImageSource CreateIconBitmap(const IconPixels& pixels, int size) {
    if (pixels.size() < static_cast<size_t>(size) * static_cast<size_t>(size) * 4) {
        return nullptr;
    }
    try {
        winrt::Microsoft::UI::Xaml::Media::Imaging::WriteableBitmap bitmap(size, size);
        auto access = bitmap.PixelBuffer().as<::Windows::Storage::Streams::IBufferByteAccess>();
        uint8_t* buffer{};
        if (SUCCEEDED(access->Buffer(&buffer)) && buffer) {
            std::memcpy(buffer, pixels.data(), static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
            bitmap.Invalidate();
            return bitmap;
        }
    } catch (winrt::hresult_error const&) {
    }
    return nullptr;
}

winrt::Microsoft::UI::Xaml::Media::ImageSource CreateHIconBitmap(HICON icon, int size) {
    if (!icon || size <= 0) {
        return nullptr;
    }
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP dib = dc ? CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    winrt::Microsoft::UI::Xaml::Media::ImageSource result{nullptr};
    if (dc && dib && bits) {
        HGDIOBJ previous = SelectObject(dc, dib);
        ZeroMemory(bits, static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
        if (DrawIconEx(dc, 0, 0, icon, size, size, 0, nullptr, DI_NORMAL)) {
            IconPixels pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
            std::memcpy(pixels.data(), bits, pixels.size());
            bool alpha = false;
            for (int i = 0; i < size * size; ++i) {
                alpha |= pixels[i * 4 + 3] != 0;
            }
            if (!alpha) {
                for (int i = 0; i < size * size; ++i) {
                    auto* pixel = pixels.data() + i * 4;
                    if (pixel[0] || pixel[1] || pixel[2]) {
                        pixel[3] = 255;
                    }
                }
            }
            result = CreateIconBitmap(pixels, size);
        }
        SelectObject(dc, previous);
    }
    if (dib) {
        DeleteObject(dib);
    }
    if (dc) {
        DeleteDC(dc);
    }
    return result;
}

ProcessIconCache::ProcessIconCache(size_t capacity) : capacity_(capacity) {
    worker_ = std::jthread([this](std::stop_token) { Worker(); });
}

ProcessIconCache::~ProcessIconCache() {
    {
        std::scoped_lock lock(mutex_);
        stopping_ = true;
    }
    cv_.notify_all();
}

std::shared_ptr<const IconPixels> ProcessIconCache::Get(const std::wstring& path) {
    if (path.empty()) {
        return nullptr;
    }
    std::scoped_lock lock(mutex_);
    if (auto it = index_.find(path); it != index_.end()) {
        lru_.splice(lru_.begin(), lru_, it->second);
        return it->second->second;
    }
    if (failed_.contains(path) || pending_.contains(path)) {
        return nullptr;
    }
    pending_.insert(path);
    queue_.push_back(path);
    cv_.notify_one();
    return nullptr;
}

bool ProcessIconCache::Contains(const std::wstring& path) {
    std::scoped_lock lock(mutex_);
    return index_.contains(path);
}

std::vector<std::pair<std::wstring, std::shared_ptr<const IconPixels>>> ProcessIconCache::TakeReady() {
    std::scoped_lock lock(mutex_);
    std::vector<std::pair<std::wstring, std::shared_ptr<const IconPixels>>> output;
    output.swap(ready_);
    return output;
}

void ProcessIconCache::Complete(const std::wstring& path, std::shared_ptr<const IconPixels> pixels) {
    std::scoped_lock lock(mutex_);
    pending_.erase(path);
    if (!pixels || pixels->empty()) {
        if (failed_.size() > 1024) {
            failed_.clear();
        }
        failed_.insert(path);
        return;
    }
    if (index_.contains(path)) {
        return;
    }
    lru_.emplace_front(path, pixels);
    index_[path] = lru_.begin();
    while (lru_.size() > capacity_) {
        index_.erase(lru_.back().first);
        lru_.pop_back();
    }
    ready_.emplace_back(path, std::move(pixels));
}

void ProcessIconCache::Worker() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    while (true) {
        std::wstring path;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_ && queue_.empty()) {
                break;
            }
            path = std::move(queue_.front());
            queue_.pop_front();
        }
        auto pixels = ExtractProcessIconPixels(path);
        Complete(path, std::move(pixels));
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
}

} // namespace sysmon::ui
