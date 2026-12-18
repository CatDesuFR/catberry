// catberry-spotifyao: started by the catberry launcher (setup / remove) and by
// the Spotify shortcut it puts in place (launch). Users never type these.
#include "launch.h"
#include "shortcuts.h"
#include "version.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {
int usage() {
    std::fprintf(stderr,
                 "usage: catberry-spotifyao <setup|remove|launch [args...]|probe|-v>\n"
                 "spotifyao is set up by: catberry install spotifyao\n");
    return 2;
}
} // namespace

int main(int argc, char **argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty()) return usage();
    const std::string &cmd = args[0];
    if (cmd == "--version" || cmd == "-v") {
        std::printf("catberry-spotifyao %s\n", versionString().c_str());
        return 0;
    }
    if (cmd == "launch") return runLaunch(std::vector<std::string>(args.begin() + 1, args.end()));
    if (cmd == "probe") return runProbe();
    if (cmd == "setup") return runSetup();
    if (cmd == "remove") return runRemove();
    return usage();
}
