#include "tests.h"
#include "../src/base64.h"
#include "../src/share.h"

static std::string pack(const std::string &json) { return "chablis:1:" + toBase64(json); }

void testSettings() {
    std::string err;
    // Flags
    CHECK(knownFlags().size() == 18);
    CHECK(flagState("FFlagDebugSkyGray") == FlagState::Works);
    CHECK(flagState("DFIntTaskSchedulerTargetFps") == FlagState::Ignored);
    CHECK(flagState("DFIntS2PhysicsSenderRate") == FlagState::Blocked && !blockedReason("DFIntS2PhysicsSenderRate").empty());
    CHECK(checkFlag("FIntDebugForceMSAASamples", "4", err));
    CHECK(!checkFlag("FIntDebugForceMSAASamples", "999", err) && !checkFlag("FIntDebugForceMSAASamples", "x", err));
    CHECK(!checkFlag("FFlagDebugSkyGray", "4", err) && checkFlag("FFlagDebugSkyGray", "true", err));
    CHECK(!checkFlag("bad name\"", "1", err) && !checkFlag("", "1", err));
    CHECK(checkFlag("FIntSomethingElse", "12", err));  // ignored by Roblox, but harmless
    CHECK(presets().size() == 5 && std::string(presets()[3].name) == "Blurry" && presets()[3].flags.at("DFIntTextureQualityOverride") == "0" && presets()[3].flags.at("DFFlagTextureQualityOverrideEnabled") == "true" && std::string(presets()[2].name) == "Extreme Performance" && presets()[2].flags.at("DFIntDebugFRMQualityLevelOverride") == "1");
    for (auto &p : presets())
        for (auto &[n, v] : p.flags) CHECK(flagState(n) == FlagState::Works && checkFlag(n, v, err));
    for (auto &k : knownFlags()) CHECK(!k.suggest || checkFlag(k.name, k.suggest, err));

    // Base64
    std::string bytes("\0\xff\x10zz", 5), back;
    CHECK(fromBase64(toBase64(bytes), back) && back == bytes);
    CHECK(!fromBase64("a", back) && !fromBase64("ab*d", back));

    // Strings
    Settings a;
    a.fps = 144;
    a.flags = {{"FIntDebugForceMSAASamples", "4"}, {"FFlagDebugGraphicsPreferVulkan", "true"}};
    a.sky = "builtin:vineyard-sunset";
    std::vector<Change> ch;
    std::vector<std::string> notes;
    int previous = 0;
    for (int cap : kFpsPresets) {
        CHECK(cap > previous && cap >= kMinFps && cap <= kMaxFps);
        Settings preset;
        preset.fps = cap;
        Settings current;
        current.fps = kMinFps;
        CHECK(readString(exportString(preset), current, ch, notes, err) && notes.empty());
        CHECK(applyTicked(current, ch).fps == cap);
        previous = cap;
    }
    CHECK(previous == Settings{}.fps && previous == kMaxFps);
    CHECK(readString(pack(R"({"fps":241})"), {}, ch, notes, err) && ch.empty() && notes.size() == 1);
    std::string s = exportString(a);
    CHECK(s.rfind("chablis:1:", 0) == 0);
    CHECK(readString(s, a, ch, notes, err) && ch.empty() && notes.empty());
    CHECK(readString("  " + s + "\n", Settings{}, ch, notes, err) && ch.size() == 4);
    Settings b = applyTicked({}, ch);
    CHECK(b.fps == 144 && b.flags == a.flags && b.sky == a.sky);
    for (auto &c : ch) if (c.key == "fps") c.ticked = false;
    CHECK(applyTicked({}, ch).fps == Settings{}.fps && applyTicked({}, ch).flags == a.flags);
    // A flag the string doesn't have is offered for removal.
    CHECK(readString(exportString({}), a, ch, notes, err));
    CHECK(applyTicked(a, ch).flags.empty() && applyTicked(a, ch).sky.empty());

    // No paths leave this PC.
    Settings priv = a;
    priv.sky = "folder:/home/someone/skies";
    priv.theme = "/home/someone/my.css";
    std::string raw;
    CHECK(fromBase64(exportString(priv).substr(10), raw) && raw.find("someone") == std::string::npos);

    // Strings from strangers.
    CHECK(readString(pack(R"({"fps":60,"flags":{"DFIntS2PhysicsSenderRate":"1","FFlagDebugSkyGray":"true"},"run":"rm"})"), {}, ch, notes, err));
    CHECK(ch.size() == 2 && notes.size() == 2);
    CHECK(readString(pack(R"({"sky":"folder:/etc","theme":"../../x.css","fps":99999})"), {}, ch, notes, err) && ch.empty() && notes.size() == 3);
    CHECK(readString(pack(R"({"sky":"builtin:../../etc"})"), {}, ch, notes, err) && ch.empty());
    CHECK(readString(pack(R"({"flags":{"FFlagDebugSkyGray":{"a":1}},"fps":"60","closeOnLeave":3})"), {}, ch, notes, err) && ch.empty());
    for (const char *bad : {"", "hello", "chablis:2:e30", "chablis:1:***", "chablis:1:", "chablis:1:W10"})
        CHECK(!readString(bad, {}, ch, notes, err) && !err.empty() && ch.empty());
    CHECK(!readString("chablis:1:" + std::string(kMaxString, 'A'), {}, ch, notes, err));

    CHECK(readString(pack(R"({"sky":"builtin:nope","theme":"nope"})"), {}, ch, notes, err) && ch.empty() && notes.size() == 2);
    CHECK(!checkFlag("FIntSomethingElse", "caf\xe9", err) && !checkFlag("FIntSomethingElse", "a\nb", err));

    CHECK(conflicts(a).empty());
    a.flags["FFlagDebugSkyGray"] = "true";
    CHECK(conflicts(a).size() == 1);

    // Saving and loading
    TempDir tmp;
    Paths p = findPaths(tmp.path());
    CHECK(loadSettings(p).fps == Settings{}.fps);
    // The first start keeps what Sober already has.
    writeFile(p.soberConfig, R"({"close_on_leave": false, "fflags": {"FIntDebugForceMSAASamples": 2, "FFlagExample": true}})");
    CHECK(!loadSettings(p).closeOnLeave && loadSettings(p).flags == (Flags{{"FIntDebugForceMSAASamples", "2"}}));
    priv.packs = {"one"};
    priv.closeOnLeave = false;
    CHECK(saveSettings(p, priv));
    Settings l = loadSettings(p);
    CHECK(l.sky == priv.sky && l.theme == priv.theme && l.flags == priv.flags && l.packs == priv.packs && !l.closeOnLeave && l.fps == 144);
    // A damaged file is kept aside, said out loud, and Sober's settings are used.
    std::string note;
    writeFile(p.data / "settings.json", "{ broken");
    l = loadSettings(p, &note);
    CHECK(l.flags == (Flags{{"FIntDebugForceMSAASamples", "2"}}) && !note.empty() && slurp(p.data / "settings.json.damaged") == "{ broken" && !fs::exists(p.data / "settings.json"));
    // Flags Chablis won't take over are named.
    writeFile(p.soberConfig, R"({"fflags": {"DFIntS2PhysicsSenderRate": 1, "FFlagExample": true}})");
    CHECK(loadSettings(p, &note).flags.empty() && note.find("DFIntS2PhysicsSenderRate") != std::string::npos && note.find("Example") == std::string::npos);
    writeFile(p.data / "settings.json", R"({"fps":"x","flags":{"DFIntS2PhysicsSenderRate":"1"}})");
    CHECK(loadSettings(p).fps == Settings{}.fps && loadSettings(p).flags.empty());

    // Per-account settings: a signed-in profile keeps its own settings.json,
    // apart from the shared area and from other accounts.
    TempDir accDir;
    Paths acc = findPaths(accDir.path());
    Paths amy = acc;
    amy.profile = acc.data / "users" / "amy";
    CHECK(amy.settingsDir() == amy.profile && acc.settingsDir() == acc.data);
    Settings mine;
    mine.fps = 120;
    mine.sky = "builtin:vineyard-sunset";
    CHECK(saveSettings(amy, mine));
    CHECK(fs::exists(amy.profile / "settings.json"));  // written in the profile
    CHECK(!fs::exists(acc.data / "settings.json"));    // not in the shared area
    CHECK(loadSettings(amy).fps == 120 && loadSettings(amy).sky == mine.sky);
    CHECK(loadSettings(acc).fps == Settings{}.fps);    // the shared area is untouched
}
