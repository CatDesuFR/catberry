#include "tests.h"
#include "../src/files.h"
#include "../src/flagsets.h"

void testFlagSets() {
    Flags f;
    std::vector<std::string> notes;
    std::string err;
    // JSON, the way other launchers share flags.
    CHECK(readFlagText(R"({"FIntDebugForceMSAASamples": 2, "DFFlagDebugPauseVoxelizer": "True", "FFlagDebugSkyGray": false, "FStringMine": "hi"})", f, notes, err));
    CHECK(f == (Flags{{"FIntDebugForceMSAASamples", "2"}, {"DFFlagDebugPauseVoxelizer", "true"}, {"FFlagDebugSkyGray", "false"}, {"FStringMine", "hi"}}) && notes.empty());
    // One per line, with whatever people put between and around.
    CHECK(readFlagText("FIntDebugForceMSAASamples = 4\r\n\n  \"FFlagDebugSkyGray\": \"true\",\nFIntFRMMaxGrassDistance 0\n", f, notes, err));
    CHECK(f == (Flags{{"FIntDebugForceMSAASamples", "4"}, {"FFlagDebugSkyGray", "true"}, {"FIntFRMMaxGrassDistance", "0"}}) && notes.empty());
    // Cheats and bad values are left out and named; the rest is kept.
    CHECK(readFlagText(R"({"DFIntS2PhysicsSenderRate": 1, "FIntDebugForceMSAASamples": 99, "FFlagDebugSkyGray": true, "FIntX": [1]})", f, notes, err));
    CHECK(f == (Flags{{"FFlagDebugSkyGray", "true"}}) && notes.size() == 3);
    // Nothing usable.
    for (std::string bad : {std::string(), std::string("  \n"), std::string("{}"), std::string("{ \"FIntX\": "), std::string("[1,2]"), std::string("FFlagAlone"), "{\"a\":" + std::string(100000, '[')}) {
        err.clear();
        CHECK(!readFlagText(bad, f, notes, err) && !err.empty() && f.empty());
    }
    // What is copied can be pasted back.
    Flags mine{{"FFlagDebugSkyGray", "true"}, {"FStringMine", "a \"b\""}}, back;
    CHECK(readFlagText(flagsToJson(mine), back, notes, err) && back == mine);

    TempDir tmp;
    Paths p;
    p.data = fs::path(tmp.path()) / "data";
    CHECK(loadFlagSets(p).empty());
    CHECK(saveFlagSet(p, "Obby", mine, err) && saveFlagSet(p, "Rosé", {{"FFlagDebugSkyGray", "false"}}, err));
    CHECK(loadFlagSets(p).size() == 2 && loadFlagSets(p)["Obby"] == mine);
    CHECK(saveFlagSet(p, "Obby", {{"FFlagDebugSkyGray", "false"}}, err) && loadFlagSets(p)["Obby"].at("FFlagDebugSkyGray") == "false");
    CHECK(removeFlagSet(p, "Obby", err) && loadFlagSets(p).size() == 1);
    CHECK(!saveFlagSet(p, "", mine, err) && !saveFlagSet(p, "   ", mine, err) && !saveFlagSet(p, "FPS Boost", mine, err) && !saveFlagSet(p, "Empty", {}, err));
    CHECK(!saveFlagSet(p, std::string(41, 'a'), mine, err) && !saveFlagSet(p, "a\nb", mine, err));
    // A hand-edited file can't bring a refused flag back; a damaged one is kept aside.
    writeFile(p.data / "flag-sets.json", R"({"Bad": {"DFIntS2PhysicsSenderRate": "1", "FFlagDebugSkyGray": "true"}, "x": 5})");
    CHECK(loadFlagSets(p) == (FlagSets{{"Bad", {{"FFlagDebugSkyGray", "true"}}}}));
    writeFile(p.data / "flag-sets.json", "{ broken");
    CHECK(loadFlagSets(p).empty() && saveFlagSet(p, "New", mine, err) && loadFlagSets(p).size() == 1);
    std::string text;
    CHECK(readFile(p.data / "flag-sets.json.damaged", text) && text == "{ broken");
}
