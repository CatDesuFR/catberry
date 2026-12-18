#include "spotify_find.h"

#include <cstdlib>
#include <filesystem>

namespace {
std::string env(const char *name) {
    const char *v = std::getenv(name);
    return v ? v : "";
}
} // namespace

FindEnv realFindEnv() {
    FindEnv e;
#ifdef _WIN32
    e.home = env("USERPROFILE");
#else
    e.home = env("HOME");
#endif
    e.appdata = env("APPDATA");
    e.localappdata = env("LOCALAPPDATA");
    e.exists = [](const std::string &p) {
        std::error_code ec;
        return std::filesystem::exists(p, ec);
    };
    return e;
}

const char *kindName(SpotifyKind kind) {
    switch (kind) {
    case SpotifyKind::FlatpakUser: return "Flatpak (user)";
    case SpotifyKind::FlatpakSystem: return "Flatpak";
    case SpotifyKind::Native: return "native";
    case SpotifyKind::Snap: return "Snap";
    case SpotifyKind::WinDesktop: return "spotify.com";
    case SpotifyKind::WinStore: return "Microsoft Store";
    }
    return "?";
}

std::optional<Spotify> findSpotify(const FindEnv &env) {
#ifdef _WIN32
    std::string desktop = env.appdata + "\\Spotify\\Spotify.exe";
    if (env.exists(desktop)) return Spotify{SpotifyKind::WinDesktop, {desktop}, ""};
    std::string store = env.localappdata + "\\Microsoft\\WindowsApps\\Spotify.exe";
    if (env.exists(store)) return Spotify{SpotifyKind::WinStore, {store}, ""};
#else
    const std::string flatpakId = "com.spotify.Client";
    if (env.exists(env.home + "/.local/share/flatpak/app/" + flatpakId))
        return Spotify{SpotifyKind::FlatpakUser, {"flatpak", "run", "--user", flatpakId}, flatpakId + ".desktop"};
    if (env.exists("/var/lib/flatpak/app/" + flatpakId))
        return Spotify{SpotifyKind::FlatpakSystem, {"flatpak", "run", "--system", flatpakId}, flatpakId + ".desktop"};
    for (const char *path : {"/opt/spotify/spotify", "/usr/share/spotify/spotify", "/usr/bin/spotify"})
        if (env.exists(path)) return Spotify{SpotifyKind::Native, {path}, "spotify.desktop"};
    if (env.exists("/snap/bin/spotify")) return Spotify{SpotifyKind::Snap, {"/snap/bin/spotify"}, "spotify_spotify.desktop"};
#endif
    return std::nullopt;
}

std::string launchFailureHint(SpotifyKind kind) {
    if (kind != SpotifyKind::WinStore) return "";
    return "spotifyao can't work with the Microsoft Store version of Spotify. Uninstall it, install Spotify from "
           "spotify.com/download, then run: catberry install spotifyao --reinstall";
}
