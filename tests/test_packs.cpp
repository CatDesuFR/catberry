#include "tests.h"
#include "../src/packs.h"
#include "../src/sky.h"

#include <chrono>
#include <map>

namespace {
std::map<std::string, std::string> g_web;
int g_asked = 0;
bool fakeFetch(const std::string &url, const fs::path &file, size_t limit) {
    ++g_asked;
    auto it = g_web.find(url);
    return it != g_web.end() && it->second.size() <= limit && writeFile(file, it->second);
}
const char *kPack = R"({"id":"heaven","title":"Heaven sky","game":"Rivals","kind":["Sky"],"creator":"Someone",
  "source":"https://github.com/a/b","config":"https://example.com/heaven.json","description":"Clouds.","license":"MIT"})";
} // namespace

void testPacks() {
    auto real = packFetch;
    packFetch = fakeFetch;
    Pack pack;
    CHECK(parsePack(kPack, pack) && pack.title == "Heaven sky" && pack.kinds.size() == 1 && pack.license == "MIT" && !pack.builtIn);
    CHECK(parsePack(R"({"id":"x","title":"T","config":"https://e.com/c.json","inApp":true})", pack) && pack.license.empty() && pack.builtIn);
    for (const char *bad : {"", "[]", R"({"id":"../up","title":"T","config":"https://e.com/c"})", R"({"id":"x","title":"T","config":"http://e.com/c"})",
                            R"({"id":"x","title":"T","config":"file:///etc/passwd"})", R"({"id":"x","title":"T","config":"https://e.com/c","hidden":true})",
                            R"({"id":"x","title":7,"config":"https://e.com/c"})"})
        CHECK(!parsePack(bad, pack));
    CHECK(safeUrl("https://a.b/c%20d.png") && !safeUrl("https://a.b/c d") && !safeUrl("https://") && !safeUrl("-o/etc/x") && !safeUrl("https://a.b/\n"));
    CHECK(isImage("\x89PNG\r\n\x1a\n....") && !isImage("<html>") && isAudio("OggS....") && isAudio("RIFF....WAVE") && !isAudio("MZ"));

    std::vector<Rule> rules;
    std::vector<std::string> notes;
    std::string err, all;
    for (size_t i = 0; i < kFaces.size(); i++) {
        std::string face = kFaces[i];
        all += (i ? "," : "") + std::string(R"({"name":"Skybox)") + face + R"(","replace_ids":[1],"mode":"cdn","enabled":true,"cdn_url":"https://e.com/)" + face + R"(.png"})";
    }
    std::string config = "{\"replacement_rules\":[" + all +
        R"(,{"name":"hit sound","replace_ids":[2],"mode":"id","with_id":3,"enabled":true},
            {"name":"off","replace_ids":[4],"mode":"id","with_id":3,"enabled":false},
            {"name":"file","replace_ids":[4],"mode":"local","local_path":"/etc/passwd","enabled":true},
            {"name":"plain","replace_ids":[4],"mode":"cdn","cdn_url":"http://e.com/a.png","enabled":true}]})";
    CHECK(readRules(config, rules, notes, err) && rules.size() == 8 && notes.size() == 2);
    CHECK(rules[0].face == 0 && rules[6].face == -1 && !rules[7].ticked && hasSky(rules));
    rules[3].ticked = false;
    CHECK(!hasSky(rules));
    rules[3].ticked = true;
    for (const char *bad : {"", "[1]", "{}", R"({"replacement_rules":7})"}) CHECK(!readRules(bad, rules, notes, err) && !err.empty() && rules.empty());
    // Rules can sit in groups, inside other groups; a group that is off turns its rules off.
    CHECK(readRules(R"({"replacement_rules":[{"type":"group","name":"G","children":[{"name":"a","mode":"id","with_id":1},
        {"type":"group","name":"H","enabled":false,"children":[{"name":"b","mode":"id","with_id":1,"enabled":true}]}]}]})", rules, notes, err));
    CHECK(rules.size() == 2 && rules[0].name == "a" && rules[0].ticked && !rules[1].ticked);
    std::string deep = R"({"name":"x","mode":"id","with_id":1})";
    for (int i = 0; i < 100; i++) deep = R"({"type":"group","children":[)" + deep + "]}";
    CHECK(!readRules("{\"replacement_rules\":[" + deep + "]}", rules, notes, err));
    std::string nested = std::string(100000, '[') + std::string(100000, ']');
    CHECK(!readRules(R"({"replacement_rules":[{"name":"x","mode":"id","with_id":1,"z":)" + nested + "}]}", rules, notes, err) && !err.empty());
    // Fleasion's own presets are lists to pick from in Fleasion, not rules.
    pack.builtIn = true;
    CHECK(!fetchRules(pack, rules, notes, err) && err.find("inside Fleasion") != std::string::npos);
    readRules(config, rules, notes, err);

    TempDir tmp;
    Paths p = findPaths(tmp.path());
    parsePack(kPack, pack);
    // The faces must really be pictures.
    std::string png = slurp("tests/data/dot.png");
    for (auto f : kFaces) g_web[std::string("https://e.com/") + f + ".png"] = png;
    g_web["https://e.com/up.png"] = "<html>";
    CHECK(savePackSky(p, pack, rules, err).empty() && !err.empty() && !fs::exists(p.data / "skies/heaven"));
    g_web["https://e.com/up.png"] = png;
    g_web["https://e.com/up.png"] = slurp("tests/data/pixel.png");
    CHECK(savePackSky(p, pack, rules, err).empty() && !err.empty());
    g_web["https://e.com/up.png"] = png;
    std::string sky = savePackSky(p, pack, rules, err);
    std::array<Image, 6> faces;
    CHECK(sky == "folder:" + (p.data / "skies/heaven").string() && loadFaces(p.data / "skies/heaven", faces, err));

    fs::path out = p.data / "fleasion/heaven.json";
    CHECK(exportForFleasion(rules, out, err));
    std::string text = slurp(out);
    CHECK(text.find("hit sound") != std::string::npos && text.find("\"off\"") == std::string::npos && text.find("/etc/passwd") == std::string::npos);

    // The gallery: fetched once a day, and the old copy without internet.
    g_web.clear();
    g_asked = 0;
    std::vector<Pack> packs;
    std::string note;
    CHECK(!listPacks(p, packs, note) && !note.empty() && g_asked == 1);
    writeFile(p.data / "gallery.zip", slurp("tests/data/gallery.zip"));
    CHECK(listPacks(p, packs, note) && packs.size() == 2 && note.empty() && g_asked == 1);
    fs::last_write_time(p.data / "gallery.zip", fs::file_time_type::clock::now() - std::chrono::hours(48));
    CHECK(listPacks(p, packs, note) && packs.size() == 2 && !note.empty() && g_asked == 2);
    // Something that isn't the gallery never replaces the good copy.
    for (auto u : {"https://codeload.github.com/fleasion/packs/zip/refs/heads/main"}) g_web[u] = "<html>";
    CHECK(listPacks(p, packs, note) && packs.size() == 2 && !note.empty());
    packFetch = real;
    CHECK(!packFetch("http://127.0.0.1:9/x", p.data / "x", 10));

    // Everything that ships is credited.
    std::string credits = slurp("assets/CREDITS.md");
    for (const char *kind : {"skies", "sounds"})
        for (auto &e : fs::directory_iterator(fs::path("assets") / kind))
            CHECK(credits.find("`" + std::string(kind) + "/" + e.path().filename().string() + "`") != std::string::npos);
}
