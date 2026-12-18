#pragma once
// Plain blocking TCP to 127.0.0.1, enough for the DevTools endpoint.
#include <cstdint>
#include <string>

#ifdef _WIN32
using Socket = uintptr_t;
#else
using Socket = int;
#endif
extern const Socket kNoSocket;

Socket tcpConnectLocal(int port, int timeoutMs);
bool sendAll(Socket s, const std::string &data);
// Reads what is available, waiting up to timeoutMs. -1: closed or error, 0: timeout.
int recvSome(Socket s, std::string &out, int timeoutMs);
void closeSocket(Socket s);
// A free port on 127.0.0.1 (bound, read, released).
int freeLocalPort();
// GET http://127.0.0.1:<port><path>; empty on failure.
std::string httpGetLocal(int port, const std::string &path, int timeoutMs);
