#include "state.h"

#include "../src/version.h"

#include <algorithm>

static void step(const char *id, const std::string &title, const std::string &about, bool done, const std::string &button, const std::function<void()> &then) {
    const float w = button.empty() ? px(60) : buttonWidth(button);
    beginRow(id, title, about, w);
    if (button.empty()) ImGui::AlignTextToFramePadding(), coloured(done ? g_theme.good : g_theme.warning, done ? "Ready" : "Waits");
    else {
        ImGui::BeginDisabled(installing() || g.running);
        if (ImGui::Button(button.c_str(), {w, 0})) then();
        ImGui::EndDisabled();
    }
    endRow();
}

static void gameCard() {
    beginCard("game");
    if (g.haveGame) {
        big(g.game.title, 8);
        muted((g.game.version.empty() ? "" : "Version " + g.game.version + "  |  ") + text(g.game.dir));
    } else {
        big("Your game", 8);
        if (!g.gameProblem.empty()) coloured(g_theme.bad, g.gameProblem);
        plain("Olive works with the copy of the game you own. It does not include, download or unlock the game.");
    }
    if (!g.haveGame) {
        ImGui::BeginDisabled(working("search"));
        if (primary(working("search") ? "Looking...###find" : "Find it for me###find")) searchGames();
        ImGui::EndDisabled();
        beside("Choose its folder");
    }
    if (button(g.haveGame ? "Choose another" : "Choose its folder")) chooseGame();
    if (g.haveGame) {
        beside("Open folder");
        if (button("Open folder")) openOutside(g.game.dir);
    }
    endCard();
}

static void logCard() {
    static std::string shown;
    static Clock::time_point next;
    if (Clock::now() > next) {
        next = Clock::now() + std::chrono::milliseconds(g.running ? 1000 : 4000);
        try { shown = logTail(g.paths, 16000); } catch (const std::exception &) {}
    }
    beginCard("log");
    if (shown.empty()) muted("Nothing yet. What the game writes while it runs is shown here.");
    else {
        ImGui::BeginChild("lines", {0, px(200)}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
        const bool end = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1;
        ImGui::PushFont(nullptr, g_theme.fontSize - 3);
        ImGui::TextUnformatted(shown.c_str(), shown.c_str() + shown.size());
        ImGui::PopFont();
        if (end) ImGui::SetScrollHereY(1);
        ImGui::EndChild();
        if (ImGui::Button("Copy")) ImGui::SetClipboardText(shown.c_str()), toast("The log is copied.");
        beside("Open the whole log");
        std::error_code ec;
        if (button("Open the whole log", fs::exists(g.paths.log, ec))) openOutside(g.paths.log);
    }
    endCard();
}

static void useFolder() {
    pick(Pick::Folder, "Choose a folder for the engine", "", {}, [](const std::vector<fs::path> &f) {
        fs::path dir = f[0];
        std::error_code ec;
        for (const fs::path &d : {f[0], f[0] / "Larp"}) if (fs::exists(d / "bin" / "larp.exe", ec)) { dir = d; break; }
        if (!fs::exists(dir / "bin" / "larp.exe", ec) && !fs::is_empty(dir, ec)) return toast("That folder holds something else. Choose an empty one, or one with the engine in it.", true);
        if (dirty() && !save()) return;
        g.paths = useEngine(dir);
        g.needsKnown = false;
        reload();
        toast("The engine's folder is now " + text(dir) + ".");
    });
}

void pagePlay() {
    gameCard();

    std::string missing;
    const bool can = ready(missing);
    const bool engine = g.engine == kVersion;
    std::vector<const MakerFiles *> lack;
    for (auto &m : makerFiles()) if (wanted(m, g.card) && !has(g.paths, m)) lack.push_back(&m);
    if (!can || !lack.empty()) {
        section("What is missing");
        step("engine", "Engine",
             engine ? "Installed." : g.engine.empty() ? "The program that runs the game, " + sizeText(engineFile().size) + "."
                                 : g.engine == "damaged" ? "An install was cut short. Repairing keeps your settings, mods and saves."
                                                          : "There is a version from before Olive " + std::string(kVersion) + ". Updating keeps your settings, mods and saves.",
             engine, "", {});
        if (!lack.empty() || !engine) {
            uint64_t bytes = 0;
            std::string makers;
            for (auto *m : lack) bytes += size(*m), makers += (makers.empty() ? "" : ", ") + std::string(m->what);
            step("maker", "Files for your graphics card", lack.empty() ? "Installed." : makers + ", " + sizeText(bytes) + ", from the makers themselves.", lack.empty(), "", {});
        }
#ifndef _WIN32
        if (!engine || !g.needsKnown || !g.needs.ready()) {
            std::string what;
            if (g.needsKnown) {
                if (!g.needs.umu) what += "umu-launcher, ";
                if (g.needs.proton.empty()) what += "Proton (600 MB), ";
                if (!g.needs.prefix) what += "a Windows folder for the game, ";
                if (!what.empty()) what = "Missing: " + what.substr(0, what.size() - 2) + ".";
            } else what = engine ? "Looking..." : "umu-launcher and Proton. Looked for once the engine is there.";
            step("needs", "What Windows games need on Linux", what, false, "", {});
        }
#endif
        if (!(engine && lack.empty() && (!g.needsKnown || g.needs.ready()))) {
            ImGui::BeginDisabled(installing() || g.running);
            if (primary(installing() ? "Installing...###all" : g.engine == "other" ? "Update###all" : g.engine == "damaged" ? "Repair###all" : "Install everything###all")) installAll();
            ImGui::EndDisabled();
        }
    }
    if (engine && g.needsKnown && !g.needs.programs.empty()) {
        std::string names;
        for (auto &n : g.needs.programs) names += (names.empty() ? "" : ", ") + n;
        step("programs", "Programs the game can do without", names + ". Your system asks for your password to install them.", false, "Install", installAll);
    }

    section("How it starts");
    bool on;
    if (switchRow("small", "Play as the smaller console", "The game then uses less memory. Try it with 8 GB or less on the card.", g.config.start.seriesS, on)) g.config.start.seriesS = on;
    if (switchRow("min", "Put Olive away while the game runs", "", g.config.minimise, on)) g.config.minimise = on;
    beginRow("more", "More start options", "For experts. Passed on to the game as they are.", px(260));
    if (input("##more", "none", g.config.moreText)) {
        try { g.config.start.more = words(g.config.moreText); } catch (const Fail &) { g.config.start.more.clear(); }
    }
    endRow();
    try { words(g.config.moreText); } catch (const Fail &e) { coloured(g_theme.bad, e.what()); }

    if (!g.engine.empty()) {
        section("Engine");
        beginCard("engine-folder");
        plain(text(g.paths.engine));
        small(engine ? "Version " + std::string(kVersion) : "Not up to date");
        if (button("Open folder##engine")) openOutside(g.paths.engine);
        beside("Use another folder");
        if (button("Use another folder", !installing() && !g.running)) useFolder();
        beside("Check every file");
        if (button("Check every file", engine && !installing() && !g.running))
            work("check", [p = g.paths](const Report &r) -> Then {
                auto wrong = checkEngine(p, r);
                if (!wrong.empty()) { std::error_code ec; fs::remove(p.engine / "engine.json", ec); }
                for (auto &f : checkMakerFiles(p, r)) wrong.push_back(f);
                return [wrong] {
                    reload();
                    if (wrong.empty()) toast("Every file is right.");
                    else toast(std::to_string(wrong.size()) + " files are wrong, " + wrong[0] + " first. Press the button below to put them right.", true);
                };
            }, true);
        endCard();
        for (auto &m : makerFiles()) {
            const bool there = has(g.paths, m);
            if (!there && !engine) continue;
            const std::string b = there ? "Remove" : "Get";
            step(m.id, m.what, std::string(m.maker) + ", " + sizeText(size(m)) + (wanted(m, g.card) ? "" : ". Not needed for your card."), there, b, [&m, there] {
                if (there) {
                    try { remove(g.paths, m); } catch (const std::exception &e) { toast(e.what(), true); }
                    return;
                }
                Ask a;
                a.title = std::string(m.maker) + "'s licence", a.yes = "Accept and get it";
                a.body = [&m, t = licenceText(m.licence)] { ImGui::BeginChild("licence", {0, px(260)}, ImGuiChildFlags_Borders), small(t), ImGui::EndChild(); };
                a.then = [&m](const std::string &) {
                    work("install", [p = g.paths, &m](const Report &r) -> Then { install(p, m, r); return [] { toast("Installed."); }; }, true);
                };
                ask(a);
            });
        }
    }
    section("Log");
    logCard();
}

void pageAbout() {
    beginCard("about");
    big("Olive " + std::string(kVersion), 8);
    plain("A launcher for your own copy of the game: it installs an engine, starts the game, and changes skies, sounds, mods, controls and looks.");
    muted("For offline play only. The game is not included.");
    endCard();
    section("Licences");
    beginCard("licences");
    plain("Olive is free software under the GNU General Public License, version 3 or later. The engine is a changed LarpCity 1.4.3, under the same licence; every change is in olive.patch, which comes with Olive's source.");
    for (auto *name : {"Olive", "NVIDIA", "AMD", "Intel", "Microsoft"}) {
        if (!ImGui::TreeNode(name)) continue;
        static std::map<std::string, std::string> texts;
        auto &t = texts[name];
        if (t.empty()) t = licenceText(std::string(name) + ".txt");
        ImGui::BeginChild(name, {0, px(260)}, ImGuiChildFlags_Borders);
        small(t);
        ImGui::EndChild();
        ImGui::TreePop();
    }
    small("Also used: Dear ImGui, miniaudio, stb and JSON for Modern C++ (MIT or public domain), and the Roboto font (Apache 2.0).");
    endCard();
    section("Folders");
    for (auto &[title, dir] : std::vector<std::pair<std::string, fs::path>>{{"Olive's own: slots, themes, looks", g.paths.own}, {"Engine and mods", g.paths.engine}, {"Settings and saves of the game", g.paths.data}}) {
        std::error_code ec;
        beginRow(title, title, text(dir), buttonWidth("Open"));
        if (button("Open", fs::exists(dir, ec))) openOutside(dir);
        endRow();
    }
    beginCard("card");
    plain("Graphics card: " + (g.card.name.empty() ? makerName(g.card.maker) : g.card.name) + (g.card.memoryMb ? ", " + std::to_string((g.card.memoryMb + 512) / 1024) + " GB" : ""));
    endCard();
}
