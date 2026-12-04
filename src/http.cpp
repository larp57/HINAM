#include "http.hpp"
#include <stdexcept>
#include <vector>

namespace hinam {
struct InternetHandle {
    HINTERNET handle;
    ~InternetHandle() { if (handle) WinHttpCloseHandle(handle); }
};
static std::runtime_error network_error(bool cancelled) {
    return std::runtime_error(cancelled ? "Request cancelled." :
        "Local Ollama did not respond. Install or start Ollama, then check the connection.");
}
LocalHttp::~LocalHttp() { cancel(); }
void LocalHttp::cancel() {
    cancelled_ = true;
    std::lock_guard lock(mutex_);
    if (active_) { WinHttpCloseHandle(active_); active_ = nullptr; }
}
std::string LocalHttp::request(unsigned short port, const std::wstring& path, const std::string& body, int receiveTimeoutMs) {
    if (cancelled_) throw network_error(true);
    InternetHandle session{WinHttpOpen(L"HINAM/0.1", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                       WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.handle) throw network_error(cancelled_);
    WinHttpSetTimeouts(session.handle, 3000, 3000, 10000, body.empty() ? 5000 : receiveTimeoutMs);
    InternetHandle connection{WinHttpConnect(session.handle, L"127.0.0.1", port, 0)};
    if (!connection.handle) throw network_error(cancelled_);
    HINTERNET requestHandle = WinHttpOpenRequest(connection.handle, body.empty() ? L"GET" : L"POST",
        path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!requestHandle) throw network_error(cancelled_);
    {
        std::lock_guard lock(mutex_);
        if (cancelled_) { WinHttpCloseHandle(requestHandle); throw network_error(true); }
        active_ = requestHandle;
    }
    // Cleanup even on exceptions; cancel() can have already closed the handle.
    auto cleanup = [this, requestHandle] {
        std::lock_guard lock(mutex_);
        if (active_ == requestHandle) { WinHttpCloseHandle(active_); active_ = nullptr; }
    };
    try {
        DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(requestHandle, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
        const wchar_t* headers = body.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : L"Content-Type: application/json\r\n";
        if (!WinHttpSendRequest(requestHandle, headers, body.empty() ? 0 : static_cast<DWORD>(-1),
              body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()),
              static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0) ||
            !WinHttpReceiveResponse(requestHandle, nullptr)) throw network_error(cancelled_);
        DWORD status = 0, size = sizeof(status);
        if (!WinHttpQueryHeaders(requestHandle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
            throw network_error(cancelled_);
        std::string response;
        char buffer[8192];
        DWORD received = 0;
        do {
            if (cancelled_ || !WinHttpReadData(requestHandle, buffer, sizeof(buffer), &received))
                throw network_error(cancelled_);
            response.append(buffer, received);
            if (response.size() > 2 * 1024 * 1024) throw std::runtime_error("Service response exceeds the size limit.");
        } while (received);
        if (status != 200) {
            if (status == 404) throw std::runtime_error("Model or API endpoint not found. Install a model or select an available one.");
            throw std::runtime_error("Ollama returned HTTP " + std::to_string(status) + ". Check the model and available memory.");
        }
        cleanup();
        return response;
    } catch (...) { cleanup(); throw; }
}
}
