#include "tests.h"

#include "../src/roblox_session.h"

void testRobloxSession() {
    // The default path points at Sober's cookie file under the home dir.
    {
        const auto p = roblox::defaultSoberCookieFile("/home/u");
        CHECK(p.string().find(".var/app/org.vinegarhq.Sober/data/sober/cookies") != std::string::npos);
    }
    // A cookie file carrying .ROBLOSECURITY is returned whole; loggedIn is true.
    {
        TempDir tmp;
        const fs::path file = fs::path(tmp.path()) / "cookies";
        CHECK(writeFile(file, ".RBXIDCHECK=aa; .ROBLOSECURITY=FAKETOKEN; GuestData=bb"));
        const auto cookie = roblox::readSessionCookie(file);
        CHECK(cookie.find(".ROBLOSECURITY=FAKETOKEN") != std::string::npos);
        CHECK(roblox::loggedIn(file));
    }
    // Surrounding whitespace/newlines are trimmed but the pairs are kept.
    {
        TempDir tmp;
        const fs::path file = fs::path(tmp.path()) / "cookies";
        CHECK(writeFile(file, "\n  .ROBLOSECURITY=TOK; x=1 \n"));
        const auto cookie = roblox::readSessionCookie(file);
        CHECK(cookie == ".ROBLOSECURITY=TOK; x=1");
    }
    // A cookie carrying an interior newline is rejected (no header injection).
    {
        TempDir tmp;
        const fs::path file = fs::path(tmp.path()) / "cookies";
        CHECK(writeFile(file, ".ROBLOSECURITY=TOK\nInjected: bad"));
        CHECK(roblox::readSessionCookie(file).empty());
        CHECK(!roblox::loggedIn(file));
    }
    // No .ROBLOSECURITY → empty, not logged in.
    {
        TempDir tmp;
        const fs::path file = fs::path(tmp.path()) / "cookies";
        CHECK(writeFile(file, ".RBXIDCHECK=aa; GuestData=bb"));
        CHECK(roblox::readSessionCookie(file).empty());
        CHECK(!roblox::loggedIn(file));
    }
    // Missing file → empty, no throw.
    {
        TempDir tmp;
        const fs::path file = fs::path(tmp.path()) / "nope";
        CHECK(roblox::readSessionCookie(file).empty());
        CHECK(!roblox::loggedIn(file));
    }
}
