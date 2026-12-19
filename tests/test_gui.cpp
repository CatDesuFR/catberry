#include "../gui/logic.h"
#include "test.h"

#include <fstream>
#include <sstream>

namespace {
bool hasAction(const std::vector<ToolAction> &actions, const std::string &label, const std::vector<std::string> &args) {
    for (const auto &a : actions)
        if (a.label == label && a.args == args) return true;
    return false;
}
} // namespace

void testGui() {
    // Questions from the launcher, read from output that has no newline yet.
    CHECK(detectPrompt("Remove ac's settings too? [y/N] ") == Prompt::YesNoDefaultNo);
    CHECK(detectPrompt("done\nInstall the update? [Y/n] ") == Prompt::YesNoDefaultYes);
    CHECK(detectPrompt("Keep? [y/N] \n") == Prompt::None);  // already answered
    CHECK(detectPrompt("done\n") == Prompt::None);
    CHECK(detectPrompt("") == Prompt::None);

    CHECK(!toolOnPlatform("scan", false));
    CHECK(toolOnPlatform("scan", true));
    CHECK(!toolOnPlatform("roofce", true));
    CHECK(!toolOnPlatform("vskm", true));
    CHECK(toolOnPlatform("ac", true) && toolOnPlatform("ac", false));
    CHECK(!toolOnPlatform("catberry", false));  // the launcher has no card

    auto cbmm = toolActions("cbmm", false, "");
    CHECK(hasAction(cbmm, "Load", {"cbmm", "load"}));
    CHECK(hasAction(cbmm, "Unload", {"cbmm", "unload"}));
    CHECK(hasAction(cbmm, "Status", {"cbmm", "status"}));
    auto ac = toolActions("ac", false, "");
    CHECK(ac.size() == 1 && ac[0].label == "Open" && ac[0].detached && (ac[0].args == std::vector<std::string>{"ac", "gui"}));
    auto vskm = toolActions("vskm", false,
        "catberry vskm 1.0.3 plugins:\n\n  MF   loaded   Misc Fixes\n       Screen share sound.\n  TS   -        Theme Stealer\n       Copies themes.\n\nLoad one with: catberry vskm load NAME\n");
    CHECK(vskm.size() == 2);
    CHECK(hasAction(vskm, "Turn MF off", {"vskm", "unload", "MF"}));
    CHECK(hasAction(vskm, "Turn TS on", {"vskm", "load", "TS"}));
    auto scan = toolActions("scan", true, "");
    CHECK(hasAction(scan, "Check Roblox", {"scan", "roblox"}) && hasAction(scan, "Check CS2", {"scan", "cs2"}) &&
          hasAction(scan, "Check EAC games", {"scan", "ezac"}));
    CHECK(toolActions("spotifyao", false, "").empty());

    auto row = versionRow("1.1.11", {"1.1.12", "1.1.11", "1.1.9"});
    CHECK(row.newest == "1.1.12" && row.updatable);
    row = versionRow("1.1.12", {"1.1.9", "1.1.12"});
    CHECK(row.newest == "1.1.12" && !row.updatable);
    row = versionRow("", {"1.0.0"});
    CHECK(!row.updatable && row.newest == "1.0.0");
    row = versionRow("2.0.0", {});
    CHECK(!row.updatable && row.newest.empty());

    std::vector<GuiCreator> creators;
    CHECK(parseCreators(R"([{"name":"CatDesu","handle":"CatDesuFR","bio":"Studying \"CPP\"","links":[{"label":"GitHub","url":"https://github.com/CatDesuFR"}],"song":null}])", creators));
    CHECK(creators.size() == 1 && creators[0].name == "CatDesu" && creators[0].bio == "Studying \"CPP\"");
    CHECK(creators[0].links.size() == 1 && creators[0].links[0].second == "https://github.com/CatDesuFR");
    CHECK(creators[0].song.empty());
    CHECK(parseCreators(R"([{"name":"X"}])", creators) && creators.size() == 1 && creators[0].handle.empty());
    CHECK(!parseCreators("{bad", creators));
    CHECK(!parseCreators(R"([{"handle":"no name"}])", creators));
}
