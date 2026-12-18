#include "paths.h"

#include <cstdlib>

namespace {
std::string env(const char *name) {
    const char *v = std::getenv(name);
    return v ? v : "";
}
} // namespace

#ifdef _WIN32
std::string homeDir() { return env("USERPROFILE"); }

Paths defaultPaths() {
    return {env("LOCALAPPDATA") + "\\catberry\\spotifyao", homeDir() + "\\Music\\spotifyao"};
}
#else
std::string homeDir() { return env("HOME"); }

Paths defaultPaths() {
    std::string xdg = env("XDG_DATA_HOME");
    std::string base = xdg.empty() ? homeDir() + "/.local/share" : xdg;
    return {base + "/catberry/spotifyao", homeDir() + "/Music/spotifyao"};
}
#endif
