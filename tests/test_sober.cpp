#include "tests.h"
#include "../src/sober.h"

namespace {
const char *kConfig = R"(// Sober says: "fflags": {} in a comment must not confuse anyone
{
    "close_on_leave": true, // trailing note
    "nested": { "fflags": { "Inner": 1 } },
    "fflags": {
        "FFlagExample": true
    },
    "some_future_key": [1, 2, "}"]
}
)";
const char *kXml = "<roblox>\n\t<int name=\"FramerateCap\">120</int>\n\t<int name=\"Other\">120</int>\n</roblox>\n";
} // namespace

void testSober() {
    TempDir tmp;
    Paths p = findPaths(tmp.path());
    std::string err;
    Flags f;

    CHECK(!setFlags(p, {{"FFlagDebugSkyGray", "true"}}, err) && !err.empty());  // no Sober yet

    writeFile(p.soberConfig, kConfig);
    CHECK(readFlags(p, f, err) && f.size() == 1 && f["FFlagExample"] == "true");

    CHECK(setFlags(p, {{"FFlagDebugSkyGray", "true"}, {"FIntDebugForceMSAASamples", "4"}}, err));
    std::string now = slurp(p.soberConfig);
    CHECK(now.find("// Sober says") == 0 && now.find("// trailing note") != std::string::npos);
    CHECK(now.find("\"some_future_key\": [1, 2, \"}\"]") != std::string::npos);
    CHECK(now.find("\"Inner\": 1") != std::string::npos);
    CHECK(now.find("\"FIntDebugForceMSAASamples\": 4") != std::string::npos);  // a number, not text
    CHECK(now.find("\"FFlagDebugSkyGray\": true") != std::string::npos);
    CHECK(readFlags(p, f, err) && f.size() == 2 && !f.count("FFlagExample"));

    // The first change makes the backup; later ones leave it alone.
    CHECK(slurp(p.backups() / "config.json") == kConfig);
    CHECK(setFlags(p, {}, err) && readFlags(p, f, err) && f.empty());
    CHECK(slurp(p.backups() / "config.json") == kConfig);

    CHECK(setCloseOnLeave(p, false, err));
    CHECK(slurp(p.soberConfig).find("\"close_on_leave\": false, // trailing note") != std::string::npos);

    // No fflags at all: they are added.
    writeFile(p.soberConfig, "{}");
    CHECK(setFlags(p, {{"FFlagDebugSkyGray", "false"}}, err) && readFlags(p, f, err) && f["FFlagDebugSkyGray"] == "false");
    writeFile(p.soberConfig, "{ \"a\": 1 }");
    CHECK(setFlags(p, {{"X", "a\"b"}}, err) && readFlags(p, f, err) && f["X"] == "a\"b");

    // Broken JSON: an error, and not one byte changes.
    writeFile(p.soberConfig, "{ \"fflags\": { ");
    CHECK(!setFlags(p, {}, err) && !err.empty() && slurp(p.soberConfig) == "{ \"fflags\": { ");

    // Taking a switch out again: first, last and only.
    for (const char *c : {"{ \"close_on_leave\": true, \"b\": 1 }", "{ \"b\": 1, // note\n \"close_on_leave\": true }", "{ \"close_on_leave\": true }", "{ \"b\": 1 }"}) {
        writeFile(p.soberConfig, c);
        CHECK(unsetCloseOnLeave(p, err) && slurp(p.soberConfig).find("close_on_leave") == std::string::npos && readFlags(p, f, err));
        CHECK((slurp(p.soberConfig).find("\"b\": 1") != std::string::npos) == (std::string(c).find("\"b\"") != std::string::npos));
    }

    CHECK(readFpsCap(p) == 0 && !setFpsCap(p, 60, err));
    writeFile(p.basicSettings, kXml);
    CHECK(readFpsCap(p) == 120);
    CHECK(setFpsCap(p, kMaxFps, err) && readFpsCap(p) == kMaxFps);
    CHECK(slurp(p.basicSettings).find("<int name=\"Other\">120</int>") != std::string::npos);
    CHECK(!setFpsCap(p, 0, err) && !setFpsCap(p, kMaxFps + 1, err) && readFpsCap(p) == kMaxFps);
    CHECK(slurp(p.backups() / "GlobalBasicSettings_13.xml") == kXml);
}
