#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

enum class SpotifyKind { FlatpakUser, FlatpakSystem, Native, Snap, WinDesktop, WinStore };

struct Spotify {
    SpotifyKind kind;
    std::vector<std::string> command; // how to start it, before any extra arguments
    std::string desktopFile;          // Linux: the .desktop file name it installs
};

// What findSpotify looks at; tests pass a fake.
struct FindEnv {
    std::string home, appdata, localappdata;
    std::function<bool(const std::string &)> exists;
};

FindEnv realFindEnv();
std::optional<Spotify> findSpotify(const FindEnv &env);
const char *kindName(SpotifyKind kind);
// What to tell the user when Spotify never opens its debugging port; empty if
// there is nothing more useful than "reopen Spotify".
std::string launchFailureHint(SpotifyKind kind);
