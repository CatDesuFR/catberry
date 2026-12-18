#include "../src/proc.h"
#include <chrono>
#include <filesystem>
#include "../src/spotify_find.h"
#include "test.h"

#include <set>

namespace {
FindEnv fakeEnv(std::set<std::string> present) {
    FindEnv e;
    e.home = "/home/u";
    e.appdata = "C:\\Users\\u\\AppData\\Roaming";
    e.localappdata = "C:\\Users\\u\\AppData\\Local";
    e.exists = [present](const std::string &p) { return present.count(p) > 0; };
    return e;
}
using V = std::vector<std::string>;
} // namespace

void testFind() {
#ifndef _WIN32
    auto s = findSpotify(fakeEnv({"/var/lib/flatpak/app/com.spotify.Client"}));
    CHECK(s && s->kind == SpotifyKind::FlatpakSystem);
    CHECK(s && s->command == V({"flatpak", "run", "--system", "com.spotify.Client"}));
    CHECK(s && s->desktopFile == "com.spotify.Client.desktop");

    s = findSpotify(fakeEnv({"/var/lib/flatpak/app/com.spotify.Client", "/home/u/.local/share/flatpak/app/com.spotify.Client"}));
    CHECK(s && s->kind == SpotifyKind::FlatpakUser);
    CHECK(s && s->command == V({"flatpak", "run", "--user", "com.spotify.Client"}));

    s = findSpotify(fakeEnv({"/opt/spotify/spotify"}));
    CHECK(s && s->kind == SpotifyKind::Native && s->command == V({"/opt/spotify/spotify"}));
    CHECK(s && s->desktopFile == "spotify.desktop");

    s = findSpotify(fakeEnv({"/snap/bin/spotify"}));
    CHECK(s && s->kind == SpotifyKind::Snap && s->desktopFile == "spotify_spotify.desktop");

    CHECK(!findSpotify(fakeEnv({})));
#else
    auto s = findSpotify(fakeEnv({"C:\\Users\\u\\AppData\\Roaming\\Spotify\\Spotify.exe"}));
    CHECK(s && s->kind == SpotifyKind::WinDesktop);
    s = findSpotify(fakeEnv({"C:\\Users\\u\\AppData\\Local\\Microsoft\\WindowsApps\\Spotify.exe"}));
    CHECK(s && s->kind == SpotifyKind::WinStore);
    CHECK(!findSpotify(fakeEnv({})));
#endif
}

void testLaunchHint() {
    CHECK(launchFailureHint(SpotifyKind::WinStore) ==
          "spotifyao can't work with the Microsoft Store version of Spotify. Uninstall it, install Spotify from "
          "spotify.com/download, then run: catberry install spotifyao --reinstall");
    CHECK(launchFailureHint(SpotifyKind::FlatpakSystem).empty());
}

// Review issue 5: only one launcher at a time decides how Spotify is started.
void testLaunchGuard() {
    std::string path = (std::filesystem::temp_directory_path() /
                        ("sao-guard-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
                           .string();
    {
        LaunchGuard a, b;
        CHECK(a.acquire(path, 100));
        CHECK(!b.acquire(path, 150));
        a.release();
        CHECK(b.acquire(path, 100));
    }
    LaunchGuard c;
    CHECK(c.acquire(path, 100)); // released when b went out of scope
    c.release();
    std::filesystem::remove(path);
}
