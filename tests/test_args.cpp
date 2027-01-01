#include "../src/args.h"
#include "test.h"

#include <vector>

namespace {
Command parse(std::vector<const char *> words) {
    std::vector<char *> argv{const_cast<char *>("catberry")};
    for (const char *w : words) argv.push_back(const_cast<char *>(w));
    return parseCommand(int(argv.size()), argv.data());
}
} // namespace

void testArgs() {
    CHECK(parse({"-gui"}).kind == Command::Gui);
    CHECK(parse({"--gui"}).kind == Command::Gui);
    CHECK(parse({"gui"}).kind == Command::Gui);
    CHECK(parse({"ac", "gui"}).kind == Command::RunTool);  // a tool's own window, not ours
    Command c = parse({"install", "roofce"});
    CHECK(c.kind == Command::Install && c.tool == "roofce" && c.version == "latest" && !c.reinstall);
    c = parse({"roofce", "install", "1.2.1"});
    CHECK(c.kind == Command::Install && c.tool == "roofce" && c.version == "1.2.1");
    c = parse({"install", "ac", "--reinstall"});
    CHECK(c.kind == Command::Install && c.tool == "ac" && c.version == "latest" && c.reinstall);
    c = parse({"ac", "install", "--reinstall", "v1.1.2"});
    CHECK(c.kind == Command::Install && c.version == "v1.1.2" && c.reinstall);
    CHECK(parse({"ac", "uninstall"}).kind == Command::Uninstall);
    c = parse({"uninstall", "ac"});
    CHECK(c.kind == Command::Uninstall && c.tool == "ac");
    c = parse({"versions", "mtools"});
    CHECK(c.kind == Command::ListVersions && c.tool == "mtools");
    CHECK(parse({"mtools", "versions"}).kind == Command::ListVersions);
    c = parse({"install", "catberry"});
    CHECK(c.kind == Command::Install && c.tool == "catberry");
    CHECK(parse({"catberry", "uninstall"}).kind == Command::Uninstall);

    c = parse({"login", "alex"});
    CHECK(c.kind == Command::Login && c.value == "alex");
    CHECK(parse({"register", "alex"}).kind == Command::Register && parse({"login"}).kind == Command::Unknown);
    CHECK(parse({"logout"}).kind == Command::Logout && parse({"whoami"}).kind == Command::WhoAmI);
    c = parse({"key", "olive", "alex#7F3K9QWX"});
    CHECK(c.kind == Command::Key && c.tool == "olive" && c.value == "alex#7F3K9QWX");
    CHECK(parse({"key", "olive"}).kind == Command::Key && parse({"key", "nope"}).kind == Command::Unknown);
    c = parse({"activate", "OLIVE-ABC"});
    CHECK(c.kind == Command::Activate && c.value == "OLIVE-ABC");
    c = parse({"chablis", "login", "alex"}); // Chablis has its own
    CHECK(c.kind == Command::RunTool && c.tool == "chablis");

    // Everything else still goes to the tool, untouched.
    c = parse({"cbmm", "load"});
    CHECK(c.kind == Command::RunTool && c.tool == "cbmm" && c.toolArgStart == 2);
    c = parse({"vskm", "load", "OD"});
    CHECK(c.kind == Command::RunTool && c.tool == "vskm" && c.toolArgStart == 2);
    c = parse({"install", "vskm"});
    CHECK(c.kind == Command::Install && c.tool == "vskm" && c.version == "latest");
    c = parse({"scan", "verify", "results_scan_1.txt"});
    CHECK(c.kind == Command::RunTool && c.tool == "scan" && c.toolArgStart == 2);
    c = parse({"install", "scan"});
    CHECK(c.kind == Command::Install && c.tool == "scan" && c.version == "latest");
    c = parse({"install", "cbmm"});
    CHECK(c.kind == Command::Install && c.tool == "cbmm" && c.version == "latest");
    c = parse({"install", "spotifyao"});
    CHECK(c.kind == Command::Install && c.tool == "spotifyao" && c.version == "latest");
    c = parse({"spotifyao", "uninstall"});
    CHECK(c.kind == Command::Uninstall && c.tool == "spotifyao");
    c = parse({"install", "chablis", "v0.1.0", "--reinstall"});
    CHECK(c.kind == Command::Install && c.tool == "chablis" && c.version == "v0.1.0" && c.reinstall);
    c = parse({"chablis", "install"});
    CHECK(c.kind == Command::Install && c.tool == "chablis" && c.version == "latest");
    c = parse({"chablis", "uninstall"});
    CHECK(c.kind == Command::Uninstall && c.tool == "chablis");
    c = parse({"chablis", "update"});
    CHECK(c.kind == Command::Update && c.tool == "chablis");
    c = parse({"versions", "chablis"});
    CHECK(c.kind == Command::ListVersions && c.tool == "chablis");
    c = parse({"chablis", "run"});
    CHECK(c.kind == Command::RunTool && c.tool == "chablis" && c.toolArgStart == 2);
    c = parse({"olive", "run"});
    CHECK(c.kind == Command::RunTool && c.tool == "olive" && c.toolArgStart == 2);
    c = parse({"olive", "use", "/games/Larp"});
    CHECK(c.kind == Command::RunTool && c.tool == "olive" && c.toolArgStart == 2);
    c = parse({"olive", "uninstall"});
    CHECK(c.kind == Command::Uninstall && c.tool == "olive");
    c = parse({"roofce", "gui"});
    CHECK(c.kind == Command::RunTool && c.tool == "roofce" && c.toolArgStart == 2);
    c = parse({"roofce"});
    CHECK(c.kind == Command::RunTool && c.tool == "roofce" && c.toolArgStart == 2);
    c = parse({"-configload", "X"});
    CHECK(c.kind == Command::RunTool && c.tool == "mtools" && c.toolArgStart == 1);
    for (const char *quick : {"-quickpick", "-quickload", "-quickunload"}) {
        c = parse({quick, "Farm"});
        CHECK(c.kind == Command::RunTool && c.tool == "mtools" && c.toolArgStart == 1);
    }

    c = parse({"update"});
    CHECK(c.kind == Command::Update && c.tool.empty());
    c = parse({"update", "ac"});
    CHECK(c.kind == Command::Update && c.tool == "ac");
    c = parse({"mtools", "update"});
    CHECK(c.kind == Command::Update && c.tool == "mtools");
    CHECK(parse({"update", "nope"}).kind == Command::Unknown);
    CHECK(parse({"update", "ac", "extra"}).kind == Command::Unknown);
    CHECK(parse({"install", "nope"}).kind == Command::Unknown);
    CHECK(parse({"install"}).kind == Command::Unknown);
    CHECK(parse({"install", "ac", "1.0", "2.0"}).kind == Command::Unknown);
    CHECK(parse({"bogus"}).kind == Command::Unknown);
    CHECK(parse({}).kind == Command::Unknown);
    CHECK(parse({"-h"}).kind == Command::Help);
    CHECK(parse({"-v"}).kind == Command::Versions_);
}
