#include "roblox_session.h"

namespace roblox {

fs::path defaultSoberCookieFile(const fs::path &home) {
    return home / ".var/app/org.vinegarhq.Sober/data/sober/cookies";
}

std::string readSessionCookie(const fs::path &file) {
    std::string raw;
    if (!readFile(file, raw, 16u << 10)) return {}; // missing / unreadable / too big
    const auto start = raw.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    const auto end = raw.find_last_not_of(" \t\r\n");
    std::string cookie = raw.substr(start, end - start + 1);
    // An interior newline would split into a second curl header; reject it.
    if (cookie.find_first_of("\r\n") != std::string::npos) return {};
    if (cookie.find(".ROBLOSECURITY=") == std::string::npos) return {}; // signed out
    return cookie;
}

bool loggedIn(const fs::path &file) { return !readSessionCookie(file).empty(); }

} // namespace roblox
