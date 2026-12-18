#include "../src/shortcuts.h"
#include "test.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {
std::string readFile(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
std::string lineStarting(const std::string &text, const std::string &prefix) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);)
        if (line.rfind(prefix, 0) == 0) return line;
    return "";
}
// Every file under dir with its content, for before/after comparisons.
std::string snapshot(const fs::path &dir) {
    std::string out;
    if (!fs::exists(dir)) return out;
    for (auto &e : fs::recursive_directory_iterator(dir))
        if (e.is_regular_file()) out += e.path().string() + "\n" + readFile(e.path()) + "\n--\n";
    return out;
}
std::string fallbackExec(const std::string &launcher, const std::string &orig, const std::string &args) {
    return "Exec=sh -c \"if [ -x \\\\\"\\\\$0\\\\\" ]; then exec \\\\\"\\\\$0\\\\\" launch \\\\\"\\\\$@\\\\\"; fi; exec " + orig +
           " \\\\\"\\\\$@\\\\\"\" " + launcher + (args.empty() ? "" : " " + args);
}
} // namespace

void testShortcuts() {
#ifndef _WIN32
    std::string original = readFile("data/com.spotify.Client.desktop");
    std::string made = makeDesktopEntry(original, "/usr/bin/catberry-spotifyao");
    CHECK(lineStarting(made, "Exec=") ==
          fallbackExec("/usr/bin/catberry-spotifyao",
                       "'/usr/bin/flatpak' 'run' '--branch=stable' '--arch=x86_64' '--command=spotify' 'com.spotify.Client'", "%U"));
    CHECK(lineStarting(made, "TryExec=").empty());
    for (const char *key : {"Name=", "Icon=", "MimeType=", "StartupWMClass=", "Categories="})
        CHECK(lineStarting(made, key) == lineStarting(original, key));

    std::string withAction = "[Desktop Entry]\nName=Spotify\nTryExec=spotify\nExec=spotify %U\nActions=Mini;\n\n"
                             "[Desktop Action Mini]\nName=Mini\nExec=spotify --minimized\n";
    made = makeDesktopEntry(withAction, "/L");
    CHECK(made.find(fallbackExec("/L", "'spotify'", "%U") + "\n") != std::string::npos);
    CHECK(made.find(fallbackExec("/L", "'spotify'", "--minimized") + "\n") != std::string::npos);
    CHECK(made.find("TryExec") == std::string::npos);

    // setup then remove leaves the user's folders exactly as they were.
    fs::path root = fs::temp_directory_path() /
                    ("sao-setup-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::path sysApps = root / "sys/applications", home = root / "home";
    fs::create_directories(sysApps);
    fs::copy_file("data/com.spotify.Client.desktop", sysApps / "com.spotify.Client.desktop");
    fs::create_directories(home / ".config/autostart");
    std::ofstream(home / ".config/autostart/com.spotify.Client.desktop") << "[Desktop Entry]\nExec=flatpak run com.spotify.Client --minimized\n";
    fs::create_directories(home / ".local/share/applications");
    std::ofstream(home / ".local/share/applications/other.desktop") << "keep me";
    std::string before = snapshot(home);

    Spotify sp{SpotifyKind::FlatpakSystem, {"flatpak", "run", "--system", "com.spotify.Client"}, "com.spotify.Client.desktop"};
    SetupEnv env{home.string(), (root / "data").string(), "/usr/bin/catberry-spotifyao", {sysApps.string()}};
    CHECK(setupShortcuts(sp, env));
    std::string ours = readFile(home / ".local/share/applications/com.spotify.Client.desktop");
    CHECK(lineStarting(ours, "Exec=").rfind("Exec=sh -c ", 0) == 0);
    CHECK(lineStarting(readFile(home / ".config/autostart/com.spotify.Client.desktop"), "Exec=") ==
          fallbackExec("/usr/bin/catberry-spotifyao", "'flatpak' 'run' 'com.spotify.Client'", "--minimized"));
    CHECK(fs::exists(root / "data/setup.json"));

    CHECK(setupShortcuts(sp, env)); // running it again is safe
    CHECK(lineStarting(readFile(home / ".config/autostart/com.spotify.Client.desktop"), "Exec=") ==
          fallbackExec("/usr/bin/catberry-spotifyao", "'flatpak' 'run' 'com.spotify.Client'", "--minimized"));

    CHECK(removeShortcuts(env));
    CHECK(snapshot(home) == before);
    CHECK(!fs::exists(root / "data/setup.json"));
    fs::remove_all(root);
#endif
}
