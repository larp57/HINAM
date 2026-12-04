#pragma once
#include <windows.h>
#include <winhttp.h>
#include <atomic>
#include <mutex>
#include <string>

namespace hinam {
// One worker owns a request. cancel() may be called by the UI thread.
class LocalHttp {
public:
    LocalHttp() = default;
    LocalHttp(const LocalHttp&) = delete;
    ~LocalHttp();
    void cancel();
    bool cancelled() const { return cancelled_.load(); }
    std::string request(unsigned short port, const std::wstring& path, const std::string& body = {},
                        int receiveTimeoutMs = 600000);
private:
    std::atomic<bool> cancelled_{false};
    std::mutex mutex_;
    HINTERNET active_ = nullptr;
};
}
