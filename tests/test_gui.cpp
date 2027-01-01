#include "../gui/logic.h"
#include "../gui/runner.h"

#include <atomic>
#include <csignal>
#include <chrono>
#include <thread>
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
    {
        const std::string out = "Hello\n@catberry-progress -1 Downloading ac 2.0.1\n@catberry-progress 42 Downloading ac 2.0.1\n:: Proceed? [Y/n] ";
        Progress p = latestProgress(out);
        CHECK(p.any && p.percent == 42 && p.what == "Downloading ac 2.0.1");
        CHECK(withoutProgress(out) == "Hello\n:: Proceed? [Y/n] ");
        CHECK(!latestProgress("Hello\n").any && !latestProgress("").any);
        CHECK(latestProgress("@catberry-progress 7 a\n@catberry-progress 9").percent == 7);
        CHECK(latestProgress("@catberry-progress 900 a\n").percent == 100);
        CHECK(!latestProgress("say @catberry-progress 7 a\n").any);
        CHECK(detectPrompt(out) == Prompt::YesNoDefaultYes);
    }
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);  // as the window does
#endif
    // Questions from the launcher, read from output that has no newline yet.
    CHECK(detectPrompt("Remove ac's settings too? [y/N] ") == Prompt::YesNoDefaultNo);
    CHECK(detectPrompt("done\nInstall the update? [Y/n] ") == Prompt::YesNoDefaultYes);
    CHECK(detectPrompt("Keep? [y/N] \n") == Prompt::None);  // already answered
    CHECK(detectPrompt("done\n") == Prompt::None);
    CHECK(detectPrompt("") == Prompt::None);

    CHECK(questionText("Downloading...\nKeep settings? [y/N] ", std::string::npos) == "Keep settings?");
    CHECK(questionText("Is this ok [y/N]: ", std::string::npos) == "Is this ok");
    // pacman: no newline after an answer; only what came after it is the question.
    std::string two = ":: Proceed? [Y/n] y:: Remove old? [y/N] ";
    CHECK(questionText(two, std::string(":: Proceed? [Y/n] y").size()) == ":: Remove old?");
    CHECK(questionText("a [y/N] b [Y/n] ", std::string::npos) == "a [y/N] b");
    CHECK(questionText("Ready? [Y/n] ", 999) == "Ready?");  // answer mark past the end: ignored

    CHECK(titled("check for updates") == "Check For Updates");
    CHECK(titled("installed 1.1.12") == "Installed 1.1.12");
    CHECK(titled("ac") == "Ac");
    CHECK(titled("don't stop: GitHub, CS2 (eac)") == "Don't Stop: GitHub, CS2 (Eac)");
    CHECK(titled("macro recorder, quick-click") == "Macro Recorder, Quick-Click");
    CHECK(titled("") == "");
    CHECK(detectPrompt("Is this ok [y/N]: ") == Prompt::YesNoDefaultNo);  // dnf
    CHECK(detectPrompt(":: Proceed with installation? [Y/n] ") == Prompt::YesNoDefaultYes);  // pacman

    auto installed = parseVersionsOutput("catberry 1.3.9\n  ac      2.0.1\n  mtools  not installed\n  cbmm    1.1.12\n  vskm    ?\n");
    CHECK(installed["catberry"] == "1.3.9" && installed["ac"] == "2.0.1" && installed["cbmm"] == "1.1.12");
    CHECK(installed.count("mtools") == 0);
    CHECK(installed["vskm"] == "?");

    std::vector<GuiRelease> releases;
    CHECK(parseReleaseList(R"([{"tag_name":"cbmm-v1.1.12","name":"cbmm 1.1.12","published_at":"2026-12-19T14:00:00Z","html_url":"https://x/c","assets":[{"name":"a"}]},{"tag_name":"catberry-v1.3.9","name":null,"published_at":"2026-12-01T00:00:00Z","html_url":"https://x/l"}])", releases));
    CHECK(releases.size() == 2 && releases[0].tag == "cbmm-v1.1.12" && releases[0].date == "2026-12-19");
    CHECK(releases[1].name == "catberry-v1.3.9" && releases[1].url == "https://x/l");
    CHECK((publishedVersions(releases, "cbmm") == std::vector<std::string>{"1.1.12"}));
    CHECK(publishedVersions(releases, "ac").empty());
    CHECK(!parseReleaseList("{}", releases));

#ifndef _WIN32
    // The runner: output arrives before a newline, an answer goes to the question.
    Runner run;
    CHECK(run.start({"sh", "-c", "printf 'Remove it? [y/N] '; read a; echo got $a; exit 3"}));
    auto waitFor = [&](auto done) {
        for (int i = 0; i < 300 && !done(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return done();
    };
    CHECK(waitFor([&] { return detectPrompt(run.output()) == Prompt::YesNoDefaultNo; }));
    run.write("y\n");
    CHECK(waitFor([&] { return !run.running(); }));
    CHECK(run.output().find("got y") != std::string::npos);
    CHECK(run.exitCode() == 3);
    CHECK(!run.start({"/nonexistent/program"}) || (waitFor([&] { return !run.running(); }) && run.exitCode() != 0));
    // Stopping a long command.
    CHECK(run.start({"sleep", "30"}));
    run.stop();
    CHECK(waitFor([&] { return !run.running(); }));

    // Something it started (in its own session) still holds the output: done
    // once the command itself has ended.
    CHECK(run.start({"sh", "-c", "setsid sleep 30 & echo hi"}));
    CHECK(waitFor([&] { return !run.running(); }));
    CHECK(run.output().find("hi") != std::string::npos);

    // Stop at a question, in a command that can't be signalled (pacman as root
    // under pkexec): it is answered No and its input closed.
    CHECK(run.start({"sh", "-c", "trap '' TERM; printf 'Proceed? [Y/n] '; read a; echo got:$a"}));
    CHECK(waitFor([&] { return detectPrompt(run.output()) != Prompt::None; }));
    run.stop();
    CHECK(waitFor([&] { return !run.running(); }));
    CHECK(run.output().find("got:n") != std::string::npos);

    // A capture is stopped by cancelCaptures() (closing the window).
    std::atomic<bool> captured{false};
    std::thread t([&] {
        std::string out;
        capture({"sleep", "30"}, out);
        captured = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    cancelCaptures();
    CHECK(waitFor([&] { return captured.load(); }));
    t.join();
#endif

    CHECK(!toolOnPlatform("scan", false));
    CHECK(toolOnPlatform("scan", true));
    CHECK(!toolOnPlatform("roofce", true));
    CHECK(!toolOnPlatform("vskm", true));
    CHECK(toolOnPlatform("ac", true) && toolOnPlatform("ac", false));
    CHECK(!toolOnPlatform("catberry", false));  // the launcher has no card

    CHECK(toolOnPlatform("chablis", false) && !toolOnPlatform("chablis", true));
    auto chablis = toolActions("chablis", false, "");
    CHECK(chablis.size() == 1 && chablis[0].detached && hasAction(chablis, "Open", {"chablis", "run"}));
    CHECK(toolActions("chablis", true, "").empty());
    CHECK(toolOnPlatform("olive", false) && toolOnPlatform("olive", true));
    auto olive = toolActions("olive", false, "");
    CHECK(olive.size() == 1 && olive[0].detached && hasAction(olive, "Open", {"olive", "run"}));
    CHECK(hasAction(toolActions("olive", true, ""), "Open", {"olive", "run"}));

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
