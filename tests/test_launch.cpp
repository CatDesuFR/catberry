#include "tests.h"
#include "../src/cli.h"
#include "../src/launch.h"
#include "../src/share.h"

#include <cstdlib>
#include <sstream>
#include <unistd.h>

namespace {
int g_windows = 0;
int fakeWindow() { ++g_windows; return 0; }
struct Result { int code; std::string out, err; };
Result run(const Paths &p, std::vector<std::string> args, const std::string &typed = "") {
    std::istringstream in(typed);
    std::ostringstream out, err;
    int code = runCommand(p, args, in, out, err, fakeWindow);
    return {code, out.str(), err.str()};
}
} // namespace

void testLaunch() {
    TempDir tmp;
    fs::path root = tmp.path(), bin = root / "bin";
    Paths p = findPaths(root);
    std::string old = std::getenv("PATH"), msg;

    // startDetached reports whether the program could actually be run.
    CHECK(!startDetached({"/chablis-no-such-program"}));
    CHECK(startDetached({"true"}));

    auto flatpak = [&](bool installed, bool running) {
        // `run` copies the config, to prove the settings were written before Roblox started.
        writeFile(bin / "flatpak", "#!/bin/sh\ncase $1 in\ninfo) exit " + std::string(installed ? "0" : "1") + ";;\nps) " +
            (running ? "echo org.vinegarhq.Sober" : "true") + ";;\nrun) cp '" + p.soberConfig.string() + "' '" + (root / "tmp-started").string() +
            "'; mv '" + (root / "tmp-started").string() + "' '" + (root / "started").string() + "';;\nesac\n");
        fs::permissions(bin / "flatpak", fs::perms::owner_all);
    };
    setenv("PATH", (bin.string() + ":" + old).c_str(), 1);
    const std::string config = "{\n    \"close_on_leave\": false,\n    \"fflags\": {}\n}\n", xml = "<r><int name=\"FramerateCap\">60</int></r>";
    writeFile(p.soberConfig, config);
    writeFile(p.basicSettings, xml);
    Settings s;
    s.flags["FIntDebugForceMSAASamples"] = "4";

    flatpak(false, false);
    CHECK(launch(p, s, msg) == LaunchResult::NoSober && msg.find("Sober") != std::string::npos && slurp(p.soberConfig) == config);
    flatpak(true, true);
    CHECK(launch(p, s, msg) == LaunchResult::AlreadyRunning && !msg.empty() && slurp(p.soberConfig) == config && slurp(p.basicSettings) == xml);
    CHECK(!undoAll(p, msg));
    flatpak(true, false);
    CHECK(launch(p, s, msg) == LaunchResult::Started);
    for (int i = 0; i < 100 && !fs::exists(root / "started"); i++) usleep(20000);
    CHECK(slurp(root / "started").find("\"FIntDebugForceMSAASamples\": 4") != std::string::npos);
    CHECK(readFpsCap(p) == kMaxFps && slurp(p.soberConfig).find("\"close_on_leave\": true") != std::string::npos);

    CHECK(undoAll(p, msg) && slurp(p.basicSettings) == xml);
    Flags f;
    CHECK(readFlags(p, f, msg) && f.empty() && slurp(p.soberConfig).find("\"close_on_leave\": false") != std::string::npos);

    // A shared custom cap survives saving and reaches the normal launch settings.
    Settings custom;
    custom.fps = 137;
    std::vector<Change> changes;
    std::vector<std::string> warnings;
    CHECK(readString(exportString(custom), {}, changes, warnings, msg));
    CHECK(saveSettings(p, applyTicked({}, changes)));
    CHECK(applySettings(p, loadSettings(p), warnings, msg) && readFpsCap(p) == 137);
    CHECK(undoAll(p, msg) && slurp(p.basicSettings) == xml);
    CHECK(saveSettings(p, Settings{}));

    // Undo puts back exactly what was there, whatever it was.
    for (std::string cap : {"-1", "0", "360"}) {
        fs::remove_all(p.backups());
        std::string before = "<r><int name=\"FramerateCap\">" + cap + "</int></r>";
        writeFile(p.basicSettings, before);
        writeFile(p.soberConfig, "{ \"fflags\": {} }");
        std::vector<std::string> notes;
        CHECK(applySettings(p, s, notes, msg) && readFpsCap(p) == kMaxFps);
        CHECK(undoAll(p, msg) && slurp(p.basicSettings) == before && slurp(p.soberConfig).find("close_on_leave") == std::string::npos);
    }
    // When Chablis can't tell whether Roblox is open, it changes nothing.
    std::string was = slurp(p.soberConfig);
    writeFile(bin / "flatpak", "#!/bin/sh\ncase $1 in\nps) exit 1;;\nesac\n");
    fs::permissions(bin / "flatpak", fs::perms::owner_all);
    CHECK(launch(p, s, msg) == LaunchResult::Failed && !msg.empty() && slurp(p.soberConfig) == was && !undoAll(p, msg));
    flatpak(true, false);

    // Sober was never opened: Chablis still starts it, so it can make its files.
    fs::remove(p.soberConfig);
    fs::remove(p.basicSettings);
    CHECK(launch(p, s, msg) == LaunchResult::Started && !msg.empty());

    // Commands
    CHECK(run(p, {}).code == 0 && run(p, {"run"}).code == 0 && g_windows == 2);
    CHECK(run(p, {"gui"}).code == 0 && run(p, {"run", "extra"}).code == 2 && g_windows == 3);
    for (const char *flag : {"-v", "-V", "--version"}) {
        Result version = run(p, {flag});
        CHECK(version.code == 0 && version.out.rfind("Chablis " CHABLIS_VERSION "\n", 0) == 0);
    }

    CHECK(run(p, {"set", "FIntDebugForceMSAASamples", "2"}).code == 0 && loadSettings(p).flags["FIntDebugForceMSAASamples"] == "2");
    CHECK(run(p, {"set", "DFIntS2PhysicsSenderRate", "1"}).code == 1 && loadSettings(p).flags.size() == 1);
    Result r = run(p, {"set", "FIntWhatever", "1"});
    CHECK(r.code == 0 && r.out.find("ignore") != std::string::npos);
    CHECK(run(p, {"unset", "FIntWhatever"}).code == 0 && run(p, {"unset", "FIntWhatever"}).code == 1);
    CHECK(run(p, {"fps", "144"}).code == 0 && loadSettings(p).fps == 144 && run(p, {"fps", "9999"}).code == 1 && run(p, {"fps", "abc"}).code == 1);
    r = run(p, {"fps"});
    CHECK(r.code == 0 && r.out.find("Saved cap: 144 FPS") != std::string::npos);
    for (int cap : kFpsPresets) CHECK(r.out.find(" " + std::to_string(cap)) != std::string::npos);
    for (auto invalid : {"0", "241", "360", "480", "720", "-1", "60.5"})
        CHECK(run(p, {"fps", invalid}).code == 1 && loadSettings(p).fps == 144);
    CHECK(run(p, {"fps", "reset", "extra"}).code == 2 && loadSettings(p).fps == 144);
    CHECK(run(p, {"fps", "reset"}).code == 0 && loadSettings(p).fps == 240);
    CHECK(loadSettings(p).flags.size() == 1 && g_windows == 3 && !fs::exists(p.basicSettings));
    CHECK(run(p, {"fps", "1"}).code == 0 && loadSettings(p).fps == 1);
    CHECK(run(p, {"fps", "max"}).code == 0 && loadSettings(p).fps == kMaxFps);
    CHECK(run(p, {"sky", "/nowhere"}).code == 1 && run(p, {"sky", "off"}).code == 0);
    CHECK(run(p, {"theme", "/nowhere.css"}).code == 1);
    std::string str = run(p, {"export"}).out;
    CHECK(str.rfind("chablis:1:", 0) == 0);
    run(p, {"fps", "100"});
    run(p, {"unset", "FIntDebugForceMSAASamples"});
    r = run(p, {"import", str}, "n\n");
    CHECK(r.out.find("FIntDebugForceMSAASamples") != std::string::npos && loadSettings(p).fps == 100);
    CHECK(run(p, {"import", str}).code == 1 && loadSettings(p).fps == 100);          // nobody to ask
    CHECK(run(p, {"import", str}, "2\n").code == 0);                                  // only the second one
    CHECK((loadSettings(p).fps == kMaxFps) != (loadSettings(p).flags.size() == 1));
    CHECK(run(p, {"import", str, "--yes"}).code == 0 && loadSettings(p).fps == kMaxFps && loadSettings(p).flags.size() == 1);
    CHECK(run(p, {"import", "nonsense", "--yes"}).code == 1);
    CHECK(run(p, {"dance"}).code == 2 && run(p, {"set", "a"}).code == 2 && run(p, {"--help"}).code == 0 && run(p, {"--version"}).code == 0);

    // Texture changes are refused while Roblox is open, or when its state is unknown.
    std::string terr;
    writeFile(p.overlay / "content/keep.png", "mine");
    flatpak(true, true);  // running
    CHECK(!replaceAssetSafely(p, "content/keep.png", "/whatever.png", terr) && !terr.empty());
    CHECK(!removeReplacementSafely(p, "content/keep.png", terr) && !terr.empty());
    writeFile(bin / "flatpak", "#!/bin/sh\ncase $1 in\nps) exit 1;;\nesac\n");  // unknown
    fs::permissions(bin / "flatpak", fs::perms::owner_all);
    CHECK(!replaceAssetSafely(p, "content/keep.png", "/whatever.png", terr) && !terr.empty());
    CHECK(slurp(p.overlay / "content/keep.png") == "mine");  // nothing was touched
    flatpak(true, false);  // not running: the guard lets the operation through
    CHECK(removeReplacementSafely(p, "content/notthere.png", terr));

    // Undo reports failure, and keeps the record, when a texture can't be restored.
    fs::remove_all(p.data);
    writeFile(p.overlay / "content/x.png", "chablis");
    writeFile(p.data / "asset-overlay.json", "{\n  \"content/x.png\": {\n    \"source\": \"/src.png\",\n    \"backedUp\": true\n  }\n}\n");
    CHECK(!undoAll(p, msg) && !msg.empty());  // the backup is missing, so it can't restore
    CHECK(slurp(p.data / "asset-overlay.json").find("content/x.png") != std::string::npos);  // record kept

    // The asset-only command checks Sober before clearing the sky or touching files.
    fs::path settings = p.data / "settings.json", skyState = p.data / "sky-applied.json";
    fs::path face = p.overlay / "android/textures/sky/sky512_ft.tex";
    fs::path tile = p.overlay / "content/x.png";
    const std::string saved = R"({"sky":"builtin:clear-day","fps":137,"futureSetting":true})";
    writeFile(settings, saved);
    writeFile(skyState, "{}");
    writeFile(face, "changed sky");
    writeFile(p.backups() / "sky/sky512_ft.tex", "prior sky");
    writeFile(p.soberConfig, config);
    writeFile(p.basicSettings, xml);
    flatpak(true, true);
    CHECK(run(p, {"restore-assets"}).code == 1 && slurp(settings) == saved && slurp(face) == "changed sky");
    writeFile(bin / "flatpak", "#!/bin/sh\nexit 1\n");
    CHECK(run(p, {"restore-assets"}).code == 1 && slurp(settings) == saved && slurp(face) == "changed sky");
    flatpak(true, false);

    // A missing texture backup doesn't prevent sky recovery or erase the texture record.
    CHECK(run(p, {"restore-assets", "extra"}).code == 2 && slurp(settings) == saved);
    CHECK(run(p, {"restore-assets"}).code == 1 && !fs::exists(skyState) && slurp(face) == "prior sky");
    CHECK(loadSettings(p).sky.empty() && loadSettings(p).fps == 137 && slurp(settings).find("futureSetting") != std::string::npos);
    CHECK(slurp(tile) == "chablis" && slurp(p.data / "asset-overlay.json").find("content/x.png") != std::string::npos);
    writeFile(p.backups() / "assetoverlay/content/x.png", "prior texture");
    CHECK(run(p, {"restore-assets"}).code == 0 && slurp(tile) == "prior texture");
    CHECK(run(p, {"restore-assets"}).code == 0 && slurp(tile) == "prior texture" && slurp(face) == "prior sky");
    CHECK(slurp(p.soberConfig) == config && slurp(p.basicSettings) == xml && slurp(p.overlay / "content/keep.png") == "mine");
    std::vector<std::string> notes;
    CHECK(applySettings(p, loadSettings(p), notes, msg) && slurp(face) == "prior sky" && !fs::exists(skyState));

    // A sky-only restore handles its own record and backups alongside an
    // independent texture replacement, even when sky recovery needs a retry.
    const std::string textureRecord = R"({"content/x.png":{"source":"/src.png","backedUp":true}})";
    const auto textureBackup = p.backups() / "assetoverlay/content/x.png";
    const auto skyBackup = p.backups() / "sky/sky512_ft.tex";
    const auto blockedFace = face.parent_path() / "sky512_up.tex";
    const auto audio = p.overlay / "content/sounds/keep.ogg";
    const std::string soberBefore = slurp(p.soberConfig), basicBefore = slurp(p.basicSettings);
    CHECK(writeFile(settings, saved) && writeFile(skyState, "{}") &&
          writeFile(face, "changed sky") && writeFile(skyBackup, "prior sky"));
    CHECK(writeFile(tile, "changed texture") && writeFile(textureBackup, "prior texture") &&
          writeFile(p.data / "asset-overlay.json", textureRecord) && writeFile(audio, "existing audio"));
    auto texturesIntact = [&] {
        return slurp(tile) == "changed texture" && slurp(textureBackup) == "prior texture" &&
               slurp(p.data / "asset-overlay.json") == textureRecord;
    };
    bool skyCleared = true;
    auto skyUnchanged = [&] {
        return !skyCleared && slurp(face) == "changed sky" && slurp(skyState) == "{}" &&
               slurp(skyBackup) == "prior sky" && texturesIntact();
    };
    {
        OverlayLock lock(p, msg);
        CHECK(lock && !restoreSky(p, msg, &skyCleared) && msg.find("lock") != std::string::npos &&
              slurp(settings) == saved && skyUnchanged());
    }
    flatpak(true, true);
    CHECK(!restoreSky(p, msg, &skyCleared) && msg.find("Roblox is open") != std::string::npos &&
          slurp(settings) == saved && skyUnchanged());
    CHECK(writeFile(bin / "flatpak", "#!/bin/sh\nexit 1\n"));
    CHECK(!restoreSky(p, msg, &skyCleared) && msg.find("Couldn't check") != std::string::npos &&
          slurp(settings) == saved && skyUnchanged());
    flatpak(true, false);
    CHECK(writeFile(settings, "[malformed"));
    CHECK(!restoreSky(p, msg, &skyCleared) && slurp(settings) == "[malformed" && skyUnchanged());
    CHECK(writeFile(settings, saved));

    CHECK(fs::create_directory(blockedFace));
    CHECK(!restoreSky(p, msg, &skyCleared) && skyCleared && msg.find("Try the restore again") != std::string::npos);
    CHECK(slurp(face) == "prior sky" && slurp(skyBackup) == "prior sky" && fs::exists(skyState) && texturesIntact());
    CHECK(loadSettings(p).sky.empty() && loadSettings(p).fps == 137 && slurp(settings).find("futureSetting") != std::string::npos);

    CHECK(fs::remove(blockedFace) && writeFile(blockedFace, "new sky face"));
    CHECK(restoreSky(p, msg, &skyCleared) && skyCleared && msg == "Restored the original sky.");
    CHECK(!fs::exists(skyState) && !fs::exists(blockedFace) && !fs::exists(skyBackup) && slurp(face) == "prior sky");
    CHECK(restoreSky(p, msg) && slurp(face) == "prior sky" && texturesIntact());
    CHECK(slurp(p.soberConfig) == soberBefore && slurp(p.basicSettings) == basicBefore && slurp(audio) == "existing audio");

    setenv("PATH", old.c_str(), 1);
}
