#include "cdp.h"

#include <random>
#include <stdexcept>

using nlohmann::json;

namespace {
uint32_t randomU32() {
    static std::mt19937 rng{std::random_device{}()};
    static std::mutex mu;
    std::lock_guard<std::mutex> lock(mu);
    return rng();
}

std::string encodeFrame(int opcode, const std::string &payload, uint32_t mask) {
    std::string f;
    f += static_cast<char>(0x80 | opcode);
    size_t n = payload.size();
    if (n < 126) {
        f += static_cast<char>(0x80 | n);
    } else if (n <= 0xFFFF) {
        f += static_cast<char>(0x80 | 126);
        f += static_cast<char>((n >> 8) & 0xFF);
        f += static_cast<char>(n & 0xFF);
    } else {
        f += static_cast<char>(0x80 | 127);
        for (int i = 7; i >= 0; --i) f += static_cast<char>((static_cast<uint64_t>(n) >> (8 * i)) & 0xFF);
    }
    unsigned char m[4] = {static_cast<unsigned char>(mask >> 24), static_cast<unsigned char>(mask >> 16),
                          static_cast<unsigned char>(mask >> 8), static_cast<unsigned char>(mask)};
    f.append(reinterpret_cast<char *>(m), 4);
    for (size_t i = 0; i < n; ++i) f += static_cast<char>(payload[i] ^ m[i % 4]);
    return f;
}

std::string base64(const unsigned char *data, size_t n) {
    static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = data[i] << 16 | (i + 1 < n ? data[i + 1] << 8 : 0) | (i + 2 < n ? data[i + 2] : 0);
        out += t[(v >> 18) & 63];
        out += t[(v >> 12) & 63];
        out += i + 1 < n ? t[(v >> 6) & 63] : '=';
        out += i + 2 < n ? t[v & 63] : '=';
    }
    return out;
}
} // namespace

std::string wsEncodeText(const std::string &payload, uint32_t mask) { return encodeFrame(1, payload, mask); }

std::optional<WsFrame> wsDecode(const std::string &buf) {
    if (buf.size() < 2) return std::nullopt;
    auto b = [&](size_t i) { return static_cast<unsigned char>(buf[i]); };
    int opcode = b(0) & 0x0F;
    bool masked = b(1) & 0x80;
    uint64_t len = b(1) & 0x7F;
    size_t pos = 2;
    if (len == 126) {
        if (buf.size() < 4) return std::nullopt;
        len = b(2) << 8 | b(3);
        pos = 4;
    } else if (len == 127) {
        if (buf.size() < 10) return std::nullopt;
        len = 0;
        for (int i = 0; i < 8; ++i) len = len << 8 | b(2 + i);
        pos = 10;
    }
    unsigned char m[4] = {0, 0, 0, 0};
    if (masked) {
        if (buf.size() < pos + 4) return std::nullopt;
        for (int i = 0; i < 4; ++i) m[i] = b(pos + i);
        pos += 4;
    }
    if (buf.size() < pos + len) return std::nullopt;
    std::string payload = buf.substr(pos, len);
    if (masked)
        for (size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<char>(payload[i] ^ m[i % 4]);
    return WsFrame{opcode, std::move(payload), pos + static_cast<size_t>(len)};
}

std::optional<std::string> pickPageTarget(const json &list) {
    if (!list.is_array()) return std::nullopt;
    for (const json &t : list) {
        if (t.value("type", "") != "page") continue;
        if (t.value("url", "").rfind("https://xpui.app.spotify.com/", 0) != 0) continue;
        std::string ws = t.value("webSocketDebuggerUrl", "");
        if (!ws.empty()) return ws;
    }
    return std::nullopt;
}

Cdp::~Cdp() { close(); }

bool Cdp::connect(int port, int timeoutMs, std::string &err) {
    json list = json::parse(httpGetLocal(port, "/json/list", timeoutMs), nullptr, false);
    auto ws = pickPageTarget(list);
    if (!ws) {
        err = "Spotify's page isn't open on port " + std::to_string(port);
        return false;
    }
    // ws://127.0.0.1:PORT/devtools/page/ID
    size_t slash = ws->find('/', 5);
    std::string path = slash == std::string::npos ? "/" : ws->substr(slash);
    sock_ = tcpConnectLocal(port, timeoutMs);
    if (sock_ == kNoSocket) {
        err = "can't connect to port " + std::to_string(port);
        return false;
    }
    unsigned char key[16];
    for (int i = 0; i < 16; i += 4) {
        uint32_t r = randomU32();
        for (int j = 0; j < 4; ++j) key[i + j] = static_cast<unsigned char>(r >> (8 * j));
    }
    std::string req = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
                      "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + base64(key, 16) +
                      "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    std::string resp;
    if (!sendAll(sock_, req)) {
        err = "WebSocket handshake failed";
        close();
        return false;
    }
    while (resp.find("\r\n\r\n") == std::string::npos)
        if (recvSome(sock_, resp, timeoutMs) <= 0) break;
    size_t end = resp.find("\r\n\r\n");
    if (end == std::string::npos || resp.compare(0, 12, "HTTP/1.1 101") != 0) {
        err = "WebSocket handshake refused: " + resp.substr(0, resp.find("\r\n"));
        close();
        return false;
    }
    std::string rest = resp.substr(end + 4);
    connected_ = true;
    reader_ = std::thread([this, rest] { readLoop(rest); });
    return true;
}

void Cdp::readLoop(std::string buf) {
    std::string message;
    while (connected_) {
        int r = recvSome(sock_, buf, 200);
        if (r < 0) break;
        while (auto f = wsDecode(buf)) {
            buf.erase(0, f->consumed);
            if (f->opcode == 8) {
                connected_ = false;
                break;
            }
            if (f->opcode == 9) {
                std::lock_guard<std::mutex> lock(sendMu_);
                sendAll(sock_, encodeFrame(10, f->payload, randomU32()));
                continue;
            }
            if (f->opcode != 0 && f->opcode != 1) continue;
            message += f->payload;
            // FIN bit lives in the byte we already consumed; Chromium sends whole
            // messages, so a complete JSON value ends the message.
            json m = json::parse(message, nullptr, false);
            if (m.is_discarded()) continue;
            message.clear();
            std::lock_guard<std::mutex> lock(mu_);
            if (m.contains("id")) {
                auto it = pending_.find(m["id"].get<int>());
                if (it != pending_.end()) {
                    it->second.set_value(std::move(m));
                    pending_.erase(it);
                }
            } else {
                events_.push_back(std::move(m));
                eventCv_.notify_one();
            }
        }
    }
    connected_ = false;
    std::lock_guard<std::mutex> lock(mu_);
    for (auto &[id, p] : pending_) p.set_value(json{{"error", {{"message", "Spotify closed the connection"}}}});
    pending_.clear();
    eventCv_.notify_all();
}

int Cdp::sendRaw(const std::string &method, const json &params, std::promise<json> *wait) {
    int id;
    {
        std::lock_guard<std::mutex> lock(mu_);
        id = ++nextId_;
        if (wait) pending_.emplace(id, std::move(*wait));
    }
    std::string text = json{{"id", id}, {"method", method}, {"params", params}}.dump(-1, ' ', false,
                                                                                         json::error_handler_t::replace);
    std::lock_guard<std::mutex> lock(sendMu_);
    if (!connected_ || !sendAll(sock_, wsEncodeText(text, randomU32()))) return -1;
    return id;
}

json Cdp::call(const std::string &method, const json &params, int timeoutMs) {
    std::promise<json> p;
    auto fut = p.get_future();
    if (!connected_) throw std::runtime_error("not connected to Spotify");
    int id = sendRaw(method, params, &p);
    if (id < 0) throw std::runtime_error("not connected to Spotify");
    if (fut.wait_for(std::chrono::milliseconds(timeoutMs)) != std::future_status::ready) {
        std::lock_guard<std::mutex> lock(mu_);
        pending_.erase(id);
        throw std::runtime_error(method + " timed out");
    }
    json m = fut.get();
    if (m.contains("error")) throw std::runtime_error(m["error"].value("message", "error"));
    return m.value("result", json::object());
}

void Cdp::send(const std::string &method, const json &params) { sendRaw(method, params, nullptr); }

std::optional<json> Cdp::nextEvent(int timeoutMs) {
    std::unique_lock<std::mutex> lock(mu_);
    eventCv_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this] { return !events_.empty() || !connected_; });
    if (events_.empty()) return std::nullopt;
    json e = std::move(events_.front());
    events_.pop_front();
    return e;
}

void Cdp::close() {
    connected_ = false;
    if (reader_.joinable() && reader_.get_id() != std::this_thread::get_id()) reader_.join();
    if (sock_ != kNoSocket) {
        closeSocket(sock_);
        sock_ = kNoSocket;
    }
}
