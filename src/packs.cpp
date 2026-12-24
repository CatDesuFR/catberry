#include "packs.h"

#include "fetch.h"
#include "safejson.h"
#include "process.h"
#include "sky.h"
#include "zip.h"

#include <algorithm>
#include <chrono>

using nlohmann::json;

namespace {
const char *kGallery = "https://codeload.github.com/fleasion/packs/zip/refs/heads/main";
constexpr size_t kGalleryLimit = 60u << 20, kConfigLimit = 8u << 20, kPictureLimit = 25u << 20;

bool curlFetch(const std::string &url, const fs::path &file, size_t limit) {
    if (!safeUrl(url)) return false;
    std::string out;
    return captureOutput({"curl", "-sfL", "--globoff", "--proto", "=https", "--proto-redir", "=https", "--connect-timeout", "10", "--max-time", "90",
                          "--max-filesize", std::to_string(limit), "-o", file.string(), "--", url}, out) &&
           [&] { std::error_code ec; auto n = fs::file_size(file, ec); return !ec && n <= limit; }();
}

std::string text(const json &j, const char *key, size_t most = 400) {
    if (!j.contains(key) || !j[key].is_string()) return "";
    std::string s = j[key];
    for (char &c : s) if (static_cast<unsigned char>(c) < 32) c = ' ';
    if (s.size() > most) {
        while (most && (static_cast<unsigned char>(s[most]) & 0xC0) == 0x80) --most;  // not inside a letter
        s.resize(most);
    }
    return s;
}

int faceOf(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    while (!name.empty() && !std::isalpha(static_cast<unsigned char>(name.back()))) name.pop_back();
    for (size_t i = 0; i < kFaces.size(); i++) {
        if (name == kFaces[i]) return int(i);
        if (name.size() > 2 && name.find("sky") != std::string::npos && name.compare(name.size() - 2, 2, kFaces[i]) == 0) return int(i);
    }
    return -1;
}

void readGroup(const json &list, bool on, int depth, std::vector<Rule> &rules, std::vector<std::string> &notes) {
    if (depth > 16) return;
    for (auto &r : list) {
        if (!r.is_object() || rules.size() >= 20000) continue;
        bool enabled = on && (!r.contains("enabled") || r["enabled"] != false);
        if (r.contains("children") && r["children"].is_array()) {
            readGroup(r["children"], enabled, depth + 1, rules, notes);
            continue;
        }
        if (!r.contains("mode") || !r["mode"].is_string()) continue;
        Rule rule;
        rule.name = text(r, "name", 120);
        if (rule.name.empty()) rule.name = "Unnamed rule";
        rule.mode = r["mode"];
        rule.url = text(r, "cdn_url", 2000);
        if (rule.mode != "id" && rule.mode != "cdn" && rule.mode != "remove") {
            notes.push_back("Left out \"" + rule.name + "\": it uses a file on its creator's PC or a feature Chablis doesn't know.");
            continue;
        }
        if (rule.mode == "cdn" && !safeUrl(rule.url)) {
            notes.push_back("Left out \"" + rule.name + "\": its download link isn't a secure one.");
            continue;
        }
        rule.face = faceOf(rule.name);
        rule.ticked = enabled;
        rule.raw = r.dump(-1, ' ', false, json::error_handler_t::replace);
        rules.push_back(rule);
    }
}

bool readGallery(const fs::path &file, std::vector<Pack> &packs) {
    packs.clear();
    Zip zip(file);
    std::string body;
    Pack pack;
    for (auto &name : zip.names())
        if (name.find("/packs/") != std::string::npos && name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0 &&
            zip.read(name, body, 1 << 20) && parsePack(body, pack))
            packs.push_back(pack);
    std::sort(packs.begin(), packs.end(), [](const Pack &a, const Pack &b) { return a.title < b.title; });
    return !packs.empty();
}
} // namespace

std::function<bool(const std::string &, const fs::path &, size_t)> packFetch = curlFetch;

bool safeUrl(const std::string &url) {
    if (url.rfind("https://", 0) != 0 || url.size() < 12 || url.size() > 2000) return false;
    return std::all_of(url.begin(), url.end(), [](unsigned char c) { return c > 32 && c < 127 && c != '"' && c != '\\' && c != '<' && c != '>'; });
}

bool isImage(const std::string &b) {
    return b.rfind("\x89PNG\r\n\x1a\n", 0) == 0 || b.rfind("\xff\xd8\xff", 0) == 0 || b.rfind("BM", 0) == 0;
}

bool isAudio(const std::string &b) {
    return b.rfind("OggS", 0) == 0 || b.rfind("ID3", 0) == 0 || b.rfind("\xff\xfb", 0) == 0 ||
           (b.rfind("RIFF", 0) == 0 && b.size() >= 12 && b.compare(8, 4, "WAVE") == 0);
}

bool parsePack(const std::string &body, Pack &pack) {
    json j = parseUntrusted(body);
    if (!j.is_object() || (j.contains("hidden") && j["hidden"] != false)) return false;
    Pack p;
    p.id = text(j, "id");
    p.title = text(j, "title", 80);
    p.game = text(j, "game", 80);
    p.creator = text(j, "creator", 80);
    p.about = text(j, "description");
    p.source = text(j, "source", 2000);
    p.config = text(j, "config", 2000);
    p.license = text(j, "license", 40);
    p.builtIn = j.contains("inApp") && j["inApp"] == true;
    if (j.contains("kind") && j["kind"].is_array())
        for (auto &k : j["kind"]) if (k.is_string() && p.kinds.size() < 10) p.kinds.push_back(k.get<std::string>().substr(0, 40));
    if (!safeUrl(p.source)) p.source.clear();
    if (p.id.empty() || p.id.size() > 100 || p.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) return false;
    if (p.title.empty() || !safeUrl(p.config)) return false;
    pack = p;
    return true;
}

bool listPacks(const Paths &paths, std::vector<Pack> &packs, std::string &note) {
    note.clear();
    fs::path file = paths.data / "gallery.zip", fresh = paths.data / "gallery-new.zip";
    std::error_code ec;
    auto when = fs::last_write_time(file, ec);
    if (!ec && fs::file_time_type::clock::now() - when < std::chrono::hours(24) && readGallery(file, packs)) return true;
    fs::create_directories(paths.data, ec);
    bool got = packFetch(kGallery, fresh, kGalleryLimit) && readGallery(fresh, packs);
    if (got) {
        fs::rename(fresh, file, ec);
        return true;
    }
    fs::remove(fresh, ec);
    if (readGallery(file, packs)) {
        note = "Couldn't reach the gallery, so this is the last list Chablis downloaded.";
        return true;
    }
    note = "Couldn't reach the gallery. Check your internet connection, then try again.";
    return false;
}

bool readRules(const std::string &body, std::vector<Rule> &rules, std::vector<std::string> &notes, std::string &error) {
    rules.clear();
    notes.clear();
    error.clear();
    json j = parseUntrusted(body);
    if (!j.is_object() || !j.contains("replacement_rules") || !j["replacement_rules"].is_array()) {
        error = "This isn't a Fleasion pack that Chablis can read.";
        return false;
    }
    readGroup(j["replacement_rules"], true, 0, rules, notes);
    if (!rules.empty()) return true;
    error = "This pack has no rules Chablis can use.";
    return false;
}

bool fetchRules(const Pack &pack, std::vector<Rule> &rules, std::vector<std::string> &notes, std::string &error) {
    TempDir tmp;
    fs::path file = fs::path(tmp.path()) / "pack.json";
    std::string body;
    rules.clear();
    notes.clear();
    if (pack.builtIn) {
        error = "This preset is already inside Fleasion. Open Fleasion and pick it from the PreJsons menu.";
        return false;
    }
    if (!packFetch(pack.config, file, kConfigLimit) || !readFile(file, body, kConfigLimit)) {
        error = "Couldn't download \"" + pack.title + "\" from its creator's page.";
        return false;
    }
    return readRules(body, rules, notes, error);
}

bool hasSky(const std::vector<Rule> &rules) {
    for (int i = 0; i < 6; i++)
        if (std::none_of(rules.begin(), rules.end(), [&](const Rule &r) { return r.ticked && r.face == i && r.mode == "cdn"; })) return false;
    return true;
}

std::string savePackSky(const Paths &paths, const Pack &pack, const std::vector<Rule> &rules, std::string &error) {
    fs::path folder = paths.data / "skies" / pack.id;
    std::array<std::string, 6> bytes;
    TempDir tmp;
    for (auto &r : rules) {
        if (!r.ticked || r.face < 0 || r.mode != "cdn" || !bytes[size_t(r.face)].empty()) continue;
        fs::path file = fs::path(tmp.path()) / kFaces[size_t(r.face)];
        std::string b;
        Image check;
        if (!packFetch(r.url, file, kPictureLimit) || !readFile(file, b, kPictureLimit) || !isImage(b) || !loadImage(b, check, 4096) || check.w < 16 || check.h < 16) {
            error = "Couldn't get a usable sky picture for \"" + r.name + "\".";
            return "";
        }
        bytes[size_t(r.face)] = b;
    }
    for (size_t i = 0; i < 6; i++) {
        if (bytes[i].empty()) { error = "This pack doesn't have all six sky pictures."; return ""; }
        const char *ext = bytes[i][0] == 'B' ? ".bmp" : bytes[i][0] == '\xff' ? ".jpg" : ".png";
        std::error_code ec;
        for (const char *old : {".bmp", ".jpg", ".png"}) fs::remove(folder / (std::string(kFaces[i]) + old), ec);
        if (!writeFile(folder / (std::string(kFaces[i]) + ext), bytes[i])) { error = "Couldn't write to " + folder.string(); return ""; }
    }
    return "folder:" + folder.string();
}

bool exportForFleasion(const std::vector<Rule> &rules, const fs::path &out, std::string &error) {
    json list = json::array();
    for (auto &r : rules) {
        if (!r.ticked) continue;
        json one = json::parse(r.raw, nullptr, false);
        one["enabled"] = true;
        list.push_back(one);
    }
    if (list.empty()) { error = "Tick at least one rule first."; return false; }
    if (writeFile(out, json{{"replacement_rules", list}}.dump(2) + "\n")) return true;
    error = "Couldn't write " + out.string();
    return false;
}
