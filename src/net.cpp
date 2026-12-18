#include "net.h"

#include <chrono>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
const Socket kNoSocket = INVALID_SOCKET;
namespace {
struct WsaInit {
    WsaInit() {
        WSADATA d;
        WSAStartup(MAKEWORD(2, 2), &d);
    }
} g_wsa;
int pollOne(Socket s, short events, int timeoutMs) {
    WSAPOLLFD p{static_cast<SOCKET>(s), events, 0};
    return WSAPoll(&p, 1, timeoutMs);
}
} // namespace
void closeSocket(Socket s) { closesocket(static_cast<SOCKET>(s)); }
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
const Socket kNoSocket = -1;
namespace {
int pollOne(Socket s, short events, int timeoutMs) {
    pollfd p{s, events, 0};
    return poll(&p, 1, timeoutMs);
}
} // namespace
void closeSocket(Socket s) { close(s); }
#endif

namespace {
sockaddr_in loopback(int port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<uint16_t>(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return a;
}
} // namespace

Socket tcpConnectLocal(int port, int timeoutMs) {
    Socket s = static_cast<Socket>(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (s == kNoSocket) return kNoSocket;
    sockaddr_in a = loopback(port);
    // Connecting to loopback either succeeds or is refused at once; the timeout
    // matters only for the reads that follow.
    (void)timeoutMs;
    if (connect(s, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0) {
        closeSocket(s);
        return kNoSocket;
    }
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&one), sizeof one);
    return s;
}

bool sendAll(Socket s, const std::string &data) {
    size_t sent = 0;
    while (sent < data.size()) {
#ifdef _WIN32
        int n = send(static_cast<SOCKET>(s), data.data() + sent, static_cast<int>(data.size() - sent), 0);
#else
        ssize_t n = send(s, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
#endif
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

int recvSome(Socket s, std::string &out, int timeoutMs) {
    int r = pollOne(s, POLLIN, timeoutMs);
    if (r == 0) return 0;
    if (r < 0) return -1;
    char buf[65536];
#ifdef _WIN32
    int n = recv(static_cast<SOCKET>(s), buf, sizeof buf, 0);
#else
    ssize_t n = recv(s, buf, sizeof buf, 0);
#endif
    if (n <= 0) return -1;
    out.append(buf, static_cast<size_t>(n));
    return static_cast<int>(n);
}

int freeLocalPort() {
    Socket s = static_cast<Socket>(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (s == kNoSocket) return 0;
    sockaddr_in a = loopback(0);
    int port = 0;
    if (bind(s, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0) {
        socklen_t len = sizeof a;
        if (getsockname(s, reinterpret_cast<sockaddr *>(&a), &len) == 0) port = ntohs(a.sin_port);
    }
    closeSocket(s);
    return port;
}

std::string httpGetLocal(int port, const std::string &path, int timeoutMs) {
    Socket s = tcpConnectLocal(port, timeoutMs);
    if (s == kNoSocket) return "";
    std::string req = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\nConnection: close\r\n\r\n";
    std::string resp;
    if (sendAll(s, req)) {
        auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < end) {
            int left = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count());
            if (recvSome(s, resp, left < 1 ? 1 : left) < 0) break;
        }
    }
    closeSocket(s);
    size_t body = resp.find("\r\n\r\n");
    if (resp.compare(0, 12, "HTTP/1.1 200") != 0 || body == std::string::npos) return "";
    return resp.substr(body + 4);
}
