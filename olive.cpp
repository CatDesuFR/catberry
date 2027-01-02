// catberry olive: the command. The window is in gui/; on Linux it is in this program, on
// Windows beside it.
#include "src/engine.h"
#include "src/needs.h"
#include "src/slots.h"
#include "src/version.h"

#include <iostream>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#define isatty _isatty
#else
#include <unistd.h>
int runWindow();
#endif

static const char kUsage[] =
    "Usage: catberry olive [COMMAND]\n"
    "  run                 open Olive\n"
    "  play                start the game\n"
    "  install             get the engine, the files for your graphics card and, on Linux,\n"
    "                      what the game needs; --accept: you read the makers' licences\n"
    "  game [FOLDER]       show or choose the folder of your own copy of the game\n"
    "  use FOLDER          keep the engine in another folder (an older Olive's or LarpCity's)\n"
    "  folder              show the engine's folder\n"
    "  needs [install]     show or install what the game needs on Linux\n"
    "  check               check every file of the engine\n"
    "  slots               list your slots\n"
    "  slot NAME           use a slot\n"
    "  pack FOLDER FILE    pack a mod's folder as a .larpmod\n"
    "  -v                  version\n"
    "The game is not included: Olive works with the copy you own.\n";

static Report toTerminal() {
    Report r;
    static std::string last;
    static int shown = -1;
    const bool window = envText("CATBERRY_GUI") == "1";
    r.say = [window](const std::string &what) {
        if (what == last) return;
        last = what, shown = -1;
        if (window) std::cout << "@catberry-progress -1 " << what << std::endl;
        else std::cout << what << std::endl;
    };
    r.progress = [window](uint64_t done, uint64_t all) {
        const int now = all ? int(done * 100 / all) : -1;
        if (now == shown || now < 0) return;
        shown = now;
        if (window) std::cout << "@catberry-progress " << now << " " << last << std::endl;
        else if (isatty(1)) std::cout << "\r  " << now << "% of " << sizeText(all) << "   " << (now == 100 ? "\n" : "") << std::flush;
    };
    return r;
}

static int play(const Paths &p, const Config &c) {
    if (!engineReady(p)) throw Fail("The engine is not installed. Run: catberry olive install");
    if (c.game.empty()) throw Fail("Choose the folder of your game first: catberry olive game FOLDER");
    const Game g = readGame(path8(c.game));
    Child child(gameStart(p, g, c.start));
    std::cout << g.title << " is starting. The log is " << text(p.log) << std::endl;
    const int code = child.exitCode();
    const std::string why = whyEnded(p, code);
    if (!why.empty()) throw Fail(why);
    return 0;
}

static void install(const Paths &p, Config &c, bool agreed) {
    if (gameRunning()) throw Fail("Close the game first.");
    const Report r = toTerminal();
    const Card card = findCard();
    std::string licences;
    for (auto &m : makerFiles()) if (wanted(m, card) && !has(p, m)) licences += "  " + std::string(m.maker) + ": " + text(asset("licences/" + std::string(m.licence))) + "\n";
    if (!licences.empty() && !c.licencesSeen && !agreed) {
        std::cout << "The files for your graphics card come from their makers, under these licences:\n" << licences;
        if (!isatty(0)) throw Fail("Read them, then run: catberry olive install --accept");
        std::cout << "Do you accept them? [y/N] " << std::flush;
        std::string answer;
        std::getline(std::cin, answer);
        if (lower(trim(answer)) != "y" && lower(trim(answer)) != "yes") throw Fail("Nothing was installed.");
    }
    if (engineReady(p)) std::cout << "The engine " << kVersion << " is installed in " << text(p.engine) << "." << std::endl;
    else installEngine(p, r);
    for (auto &m : makerFiles()) {
        if (!wanted(m, card) || has(p, m)) continue;
        ::install(p, m, r);
    }
    if (!licences.empty() && !c.licencesSeen) c.licencesSeen = true, saveConfig(p, c);
#ifndef _WIN32
    const Needs n = checkNeeds(p);
    if (!n.ready() || !n.programs.empty()) {
        const std::string note = installNeeds(p, n, r);
        if (!note.empty()) std::cout << note << std::endl;
    }
#endif
    std::cout << "Done." << std::endl;
}

static int act(const std::vector<fs::path> &given) {
    std::vector<std::string> a;
    for (auto &g : given) a.push_back(text(g));
    const std::string what = a.empty() ? "run" : a[0];
    auto folder = [&](size_t i) { std::error_code ec; fs::path f = fs::absolute(given.at(i), ec).lexically_normal(); return f.has_filename() ? f : f.parent_path(); };
    if (what == "-v" || what == "--version" || what == "version") return std::cout << "catberry-olive " << kVersion << "\n", 0;
    if (what == "-h" || what == "--help" || what == "help") return std::cout << kUsage, 0;
    if (what == "pack" && a.size() == 3) return packFolder(folder(1), folder(2)), std::cout << "Packed as " << a[2] << "\n", 0;
    Paths p = findPaths();
    if (what == "run" || what == "gui") {
#ifdef _WIN32
        const fs::path window = exeDir() / "catberry-olive-files" / "Olive.exe";
        Child child({{text(window)}, {}, {}, {}, {}, false});
        return 0;
#else
        return runWindow();
#endif
    }
    if (what == "folder") return std::cout << text(p.engine) << "\n", 0;
    if ((what == "use" || what == "setup") && a.size() == 2) {
        fs::path dir = folder(1);
        std::error_code ec;
        for (const fs::path &d : {dir, dir / "Larp"}) if (fs::exists(d / "bin" / "larp.exe", ec)) { dir = d; break; }
        if (!fs::is_directory(dir, ec)) throw Fail("That folder does not exist.");
        if (!fs::exists(dir / "bin" / "larp.exe", ec) && !fs::is_empty(dir, ec)) throw Fail("That folder holds something else. Choose an empty one, or one with the engine in it.");
        p = useEngine(dir);
        std::cout << "Olive's engine is now in " << text(dir) << "." << std::endl;
        if (!engineReady(p)) std::cout << "Run catberry olive install to " << (p.installed() ? "update" : "put") << " it there." << std::endl;
        return 0;
    }
    Config c = loadConfig(p);
    if (what == "play" && a.size() == 1) return play(p, c);
    if (what == "install" || (what == "setup" && a.size() == 1)) return install(p, c, a.size() == 2 && a[1] == "--accept"), 0;
    if (what == "game") {
        if (a.size() == 2) {
            const Game g = readGame(folder(1));
            c.game = text(g.dir);
            saveConfig(p, c);
        }
        if (c.game.empty()) throw Fail("No game chosen yet: catberry olive game FOLDER");
        const Game g = readGame(path8(c.game));
        return std::cout << g.title << (g.version.empty() ? "" : " " + g.version) << "\n" << text(g.dir) << "\n", 0;
    }
    if (what == "needs") {
        if (!p.installed()) throw Fail("The engine is not installed. Run: catberry olive install");
        Needs n = checkNeeds(p);
        if (a.size() == 2 && a[1] == "install") {
            const std::string note = installNeeds(p, n, toTerminal());
            if (!note.empty()) std::cout << note << "\n";
            n = checkNeeds(p);
        }
        std::cout << "umu-launcher: " << (n.umu ? "there" : "missing") << "\nProton: " << (n.proton.empty() ? "missing" : n.proton) << "\nProton's folder for the game: " << (n.prefix ? "there" : "missing") << "\n";
        for (auto &m : n.programs) std::cout << m << ": missing\n";
        return n.ready() ? 0 : 1;
    }
    if (what == "check") {
        const auto wrong = checkEngine(p, toTerminal()), makers = checkMakerFiles(p, toTerminal());
        for (auto &f : makers) std::cout << "wrong: " << f << "\n";
        for (auto &f : wrong) std::cout << "wrong: " << f << "\n";
        std::cout << (wrong.empty() && makers.empty() ? "Every file is right.\n" : "Run catberry olive install to repair it.\n");
        std::error_code ec;
        if (!wrong.empty() && p.installed()) fs::remove(p.engine / "engine.json", ec);  // so that install puts it right
        return wrong.empty() && makers.empty() ? 0 : 1;
    }
    if (what == "slots") {
        for (auto &s : slots(p)) std::cout << s.setup.name << (s.id == c.slot ? "  (in use)" : "") << "\n";
        return 0;
    }
    if (what == "slot" && a.size() == 2) {
        if (gameRunning()) throw Fail("Close the game before you change slots.");
        for (auto &s : slots(p)) {
            if (lower(s.setup.name) != lower(a[1]) && s.id != a[1]) continue;
            GameSettings settings(p, c.game.empty() ? "00000000" : readGame(path8(c.game)).id);
            State state(p.state());
            for (auto &gone : useSlot(p, s.id, c, settings, state, scanPacks(p.packs()))) std::cout << "Not installed any more: " << gone << "\n";
            settings.save(), state.save(), saveConfig(p, c);
            return std::cout << s.setup.name << " is in use.\n", 0;
        }
        throw Fail("There is no slot called " + a[1] + ".");
    }
    std::cerr << kUsage;
    return 2;
}

static int guarded(const std::vector<fs::path> &args) {
    try {
        return act(args);
    } catch (const std::exception &e) {
        std::cerr << "catberry-olive: " << e.what() << "\n";
        return 1;
    }
}
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    SetConsoleOutputCP(CP_UTF8);
    return guarded({argv + 1, argv + argc});
}
#else
int main(int argc, char **argv) { return guarded({argv + 1, argv + argc}); }
#endif
