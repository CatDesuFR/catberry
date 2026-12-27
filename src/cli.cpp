#include "cli.h"

#include "launch.h"
#include "preset.h"
#include "share.h"
#include "sky.h"
#include "theme.h"
#include "build-stamp.h"

#include <sstream>

namespace {
const char *kHelp = R"(chablis: launch Roblox your way (on Linux, through Sober)

  chablis run (or gui)           open the window
  chablis -v                     print the version
  chablis launch                 start Roblox with your settings
  chablis status                 show your settings
  chablis set FLAG VALUE         set a FastFlag
  chablis unset FLAG             remove a FastFlag
  chablis flags                  list the FastFlags Roblox accepts
  chablis fps                    show the saved cap and presets
  chablis fps N|max|reset        save a cap for the next Chablis launch
  chablis sky NAME|FOLDER|IMAGE|off
                                 choose a sky (chablis sky lists the built-in ones)
  chablis theme NAME|FILE.css    choose a theme
  chablis export                 print your settings as a string
  chablis import STRING [--yes]  use someone's settings, after you pick which
  chablis preset-export FILE     save a Universal Preset
  chablis preset-import FILE [--yes]
                                 preview and apply a Universal Preset
  chablis restore-assets         restore all Chablis sky and texture changes
  chablis undo                   put Sober back as it was before Chablis

Through catberry, add "catberry" in front: catberry chablis run
Settings take effect the next time Roblox starts.
)";

std::string label(const std::string &key) {
    if (key == "fps") return "Frame rate cap";
    if (key == "sky") return "Sky";
    if (key == "theme") return "Theme";
    if (key == "closeOnLeave") return "Close on leave";
    return key.rfind("flag:", 0) == 0 ? key.substr(5) : key;
}
std::string shown(const std::string &v) { return v.empty() ? "(not set)" : v; }
} // namespace

int runCommand(const Paths &paths, const std::vector<std::string> &args, std::istream &in, std::ostream &out,
               std::ostream &err, int (*window)()) {
    const std::string cmd = args.empty() ? "run" : args[0];
    const size_t n = args.empty() ? 0 : args.size() - 1;
    auto fail = [&](const std::string &why) { err << why << "\n"; return 1; };
    auto usage = [&](const char *how) { err << "Usage: chablis " << how << "\n"; return 2; };
    if (cmd == "run" || cmd == "gui") return n == 0 ? window() : usage("run");
    if (cmd == "--help" || cmd == "-h" || cmd == "help") { out << kHelp; return 0; }
    if (cmd == "-v" || cmd == "-V" || cmd == "--version") {
        out << "Chablis " CHABLIS_VERSION "\nBuild " CHABLIS_BUILD "\n";
        return 0;
    }

    if (cmd == "restore-assets") {
        if (n != 0) return usage("restore-assets");
        std::string message;
        return restoreAllAssets(paths, message) ? (out << message << "\n", 0) : fail(message);
    }

    if (cmd == "preset-export") {
        if (n != 1) return usage("preset-export FILE");
        std::string sky, error;
        if (!readSavedSky(paths, sky, error) || !exportPreset(paths, sky, args[1], error)) return fail(error);
        out << "Universal Preset exported.\n";
        return 0;
    }
    if (cmd == "preset-import") {
        if (n != 1 && (n != 2 || args[2] != "--yes")) return usage("preset-import FILE [--yes]");
        UniversalPreset preset;
        std::string sky, message;
        if (!preset.read(args[1], message)) return fail(message);
        out << preset.summary() << "\n";
        if (n == 1) {
            out << "Apply this preset? [y/N] " << std::flush;
            std::string answer;
            if (!std::getline(in, answer) || (answer != "y" && answer != "Y")) return 0;
        }
        if (!preset.apply(paths, sky, message)) return fail(message);
        out << message << "\n";
        return 0;
    }

    std::string error, heads;
    Settings s = loadSettings(paths, &heads);
    if (!heads.empty()) err << heads << "\n";
    auto save = [&](const std::string &done) {
        if (!saveSettings(paths, s)) return fail("Couldn't write to " + paths.data.string());
        out << done << "\n";
        for (auto &c : conflicts(s)) out << "Note: " << c << "\n";
        return 0;
    };

    if (cmd == "launch") {
        LaunchResult r = launch(paths, s, error);
        if (r != LaunchResult::Started) return fail(error);
        out << "Starting Roblox.\n";
        if (!error.empty()) out << error << "\n";
        return 0;
    }
    if (cmd == "undo") return undoAll(paths, error) ? (out << error << "\n", 0) : fail(error);
    if (cmd == "status") {
        out << "Frame rate cap: " << s.fps << "\nSky: " << (s.sky.empty() ? "Roblox's own" : s.sky) << "\nTheme: " << s.theme
            << "\nClose on leave: " << (s.closeOnLeave ? "on" : "off") << "\nFastFlags: " << s.flags.size() << "\n";
        for (auto &[name, v] : s.flags)
            out << "  " << name << " = " << v << (flagState(name) == FlagState::Ignored ? "  (Roblox ignores this one)" : "") << "\n";
        return 0;
    }
    if (cmd == "flags") {
        for (auto &f : knownFlags()) out << f.name << "\n    " << f.about << (f.suggest ? std::string(" Suggested: ") + f.suggest : "") << "\n";
        return 0;
    }
    if (cmd == "set") {
        if (n != 2) return usage("set FLAG VALUE");
        if (!checkFlag(args[1], args[2], error)) return fail(error);
        s.flags[args[1]] = args[2];
        return save(args[1] + " = " + args[2] + (flagState(args[1]) == FlagState::Ignored
            ? "\nRoblox will ignore this flag: it isn't on its list of allowed flags." : ""));
    }
    if (cmd == "unset") {
        if (n != 1) return usage("unset FLAG");
        if (!s.flags.erase(args[1])) return fail(args[1] + " isn't set.");
        return save("Removed " + args[1]);
    }
    if (cmd == "fps") {
        if (n == 0) {
            out << "Saved cap: " << s.fps << " FPS\nPresets:";
            for (int cap : kFpsPresets) out << " " << cap;
            out << "\nChoose " << kMinFps << " to " << kMaxFps
                << " FPS with chablis fps N, or use chablis fps reset.\n"
                << "Applies on the next Chablis launch. Actual FPS can be lower.\n";
            return 0;
        }
        if (n != 1) return usage("fps [N|max|reset]");
        if (args[1] == "reset") {
            s.fps = Settings{}.fps;
            return save("Frame rate cap: " + std::to_string(s.fps));
        }
        bool number = args[1].size() < 6 && !args[1].empty() && args[1].find_first_not_of("0123456789") == std::string::npos;
        int fps = args[1] == "max" ? kMaxFps : number ? std::stoi(args[1]) : 0;
        if (fps < kMinFps || fps > kMaxFps)
            return fail("The frame rate cap must be from " + std::to_string(kMinFps) + " to " + std::to_string(kMaxFps) + ", or max.");
        s.fps = fps;
        return save("Frame rate cap: " + std::to_string(fps));
    }
    if (cmd == "sky") {
        if (n == 0) {
            for (auto &b : builtinSkies()) out << b.id << (s.sky == "builtin:" + b.id ? "  (chosen)" : "") << "\n";
            return 0;
        }
        if (n != 1) return usage("sky NAME|FOLDER|IMAGE|off");
        std::string pick;
        if (args[1] != "off") {
            for (auto &b : builtinSkies()) if (b.id == args[1]) pick = "builtin:" + b.id;
            std::error_code ec;
            fs::path file = fs::absolute(args[1], ec);
            if (pick.empty() && !fs::exists(file, ec)) return fail("No built-in sky, folder or picture is called " + args[1] + ".");
            if (pick.empty()) {
                std::array<Image, 6> faces;
                if (!loadFaces(file, faces, error)) return fail(error);
                pick = (fs::is_directory(file, ec) ? "folder:" : "image:") + file.string();
            }
        }
        s.sky = pick;
        return save(pick.empty() ? "Using Roblox's own sky." : "Sky chosen. Games with their own sky keep it.");
    }
    if (cmd == "theme") {
        if (n != 1) return usage("theme NAME|FILE.css");
        std::string name = args[1];
        std::error_code ec;
        if (name.find_first_of("/.") != std::string::npos) name = fs::absolute(name, ec).string();
        Theme theme;
        if (!loadThemeByName(name, theme, error)) return fail(error);
        s.theme = name;
        return save("Theme: " + name);
    }
    if (cmd == "export") {
        if (n != 0) return usage("export");
        out << exportString(s) << "\n";
        return 0;
    }
    if (cmd == "import") {
        bool yes = false;
        std::string text;
        for (size_t i = 1; i < args.size(); i++) (args[i] == "--yes" ? (void)(yes = true) : (void)(text += args[i]));
        if (text.empty()) return usage("import STRING [--yes]");
        std::vector<Change> changes;
        std::vector<std::string> notes;
        if (!readString(text, s, changes, notes, error)) return fail(error);
        for (auto &note : notes) out << note << "\n";
        if (changes.empty()) { out << "Nothing to change: you already have these settings.\n"; return 0; }
        for (size_t i = 0; i < changes.size(); i++)
            out << "  " << i + 1 << ". " << label(changes[i].key) << ": " << shown(changes[i].before) << " -> " << shown(changes[i].after) << "\n";
        if (!yes) {
            out << "Apply which? (all, none, or numbers like 1 3) " << std::flush;
            std::string answer, word;
            if (!std::getline(in, answer)) return fail("\nNothing changed.");
            for (auto &c : changes) c.ticked = answer == "all" || answer == "y" || answer == "yes";
            std::istringstream words(answer);
            while (words >> word)
                if (word.size() < 5 && word.find_first_not_of("0123456789") == std::string::npos) {
                    size_t i = size_t(std::stoi(word));
                    if (i >= 1 && i <= changes.size()) changes[i - 1].ticked = true;
                }
        }
        size_t count = 0;
        for (auto &c : changes) count += c.ticked;
        if (!count) { out << "Nothing changed.\n"; return 0; }
        s = applyTicked(s, changes);
        return save("Applied " + std::to_string(count) + (count == 1 ? " change." : " changes."));
    }
    err << "Chablis doesn't know \"" << cmd << "\". Try: chablis --help\n";
    return 2;
}
