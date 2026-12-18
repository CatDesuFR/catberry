#pragma once
// A small Chrome DevTools Protocol client: one WebSocket to Spotify's page.
#include "net.h"

#include <json.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

// A client->server text frame: FIN, opcode 1, masked with `mask`.
std::string wsEncodeText(const std::string &payload, uint32_t mask);

struct WsFrame {
    int opcode;
    std::string payload;
    size_t consumed;
};
// One server frame from the front of buf (unmasked); nullopt while incomplete.
std::optional<WsFrame> wsDecode(const std::string &buf);

// webSocketDebuggerUrl of Spotify's main page in a /json/list answer.
std::optional<std::string> pickPageTarget(const nlohmann::json &list);

class Cdp {
  public:
    ~Cdp();
    // Finds Spotify's page on the port and opens its WebSocket.
    bool connect(int port, int timeoutMs, std::string &err);
    // Sends a command and waits for its answer: returns "result", throws
    // std::runtime_error with CDP's message on error, timeout or disconnect.
    nlohmann::json call(const std::string &method, const nlohmann::json &params = nlohmann::json::object(),
                        int timeoutMs = 10000);
    // Sends a command without waiting for the answer.
    void send(const std::string &method, const nlohmann::json &params = nlohmann::json::object());
    // The next event ({"method","params"}), waiting up to timeoutMs.
    std::optional<nlohmann::json> nextEvent(int timeoutMs);
    bool connected() const { return connected_; }
    void close();

  private:
    void readLoop(std::string buf);
    int sendRaw(const std::string &method, const nlohmann::json &params, std::promise<nlohmann::json> *wait);

    Socket sock_ = kNoSocket;
    std::atomic<bool> connected_{false};
    std::thread reader_;
    std::mutex sendMu_, mu_;
    std::condition_variable eventCv_;
    std::deque<nlohmann::json> events_;
    std::map<int, std::promise<nlohmann::json>> pending_;
    int nextId_ = 0;
};
