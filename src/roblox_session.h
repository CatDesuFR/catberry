// Reads the Roblox login session that Sober already stores on disk, so Chablis
// can act for the signed-in account without a second sign-in. The cookie is a
// full-account secret: callers send it only as a Cookie: header to *.roblox.com
// and never log it, store it, or place it in a URL.
#pragma once

#include "files.h"

#include <string>

namespace roblox {

// Sober's cookie file for the Roblox client, under the given home directory.
fs::path defaultSoberCookieFile(const fs::path &home);

// The cookie header value Sober holds (a "name=value; ..." string), returned
// only when it carries a .ROBLOSECURITY session; otherwise empty (missing file,
// unreadable, or signed out). Never logs the value.
std::string readSessionCookie(const fs::path &file);

// True when a usable session cookie is present.
bool loggedIn(const fs::path &file);

} // namespace roblox
