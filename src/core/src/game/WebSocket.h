#pragma once

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

// Minimal WebSocket client on WinHTTP (no extra library). Runs its own thread; text
// messages are queued and taken with Poll() from the render/game thread.
namespace gwr::core {

class WebSocket {
public:
    enum class State { Closed, Connecting, Open, Failed };

    WebSocket() = default;
    ~WebSocket();
    WebSocket(const WebSocket&) = delete;
    WebSocket& operator=(const WebSocket&) = delete;

    void Connect(const std::wstring& url);  // wss://host/path
    void Close();
    bool Send(const std::string& text);
    bool Poll(std::string* message);

    [[nodiscard]] State GetState() const { return state_.load(); }
    [[nodiscard]] std::string Error() const;

private:
    void Run(std::wstring url);

    std::atomic<State> state_{State::Closed};
    std::atomic<bool> stop_{false};
    std::thread thread_;
    mutable std::mutex mutex_;
    std::deque<std::string> inbox_;
    std::string error_;
    void* socket_ = nullptr;  // HINTERNET of the upgraded connection
};

}
