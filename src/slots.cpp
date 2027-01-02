#include "slots.h"

#include <algorithm>

static fs::path home(const Paths &p) { return p.own / "slots"; }

static std::string cleanName(const std::string &name) {
    std::string out;
    for (char c : trim(name)) if ((unsigned char)c >= 32) out += c;
    if (out.empty() || !isUtf8(out)) throw Fail("Give it a name.");
    if (out.size() > 80) throw Fail("That name is too long.");
    return out;
}
static Json toJson(const Setup &s) {
    return {{"format", 1}, {"name", s.name}, {"settings", s.settings}, {"mods", s.mods}, {"console", s.seriesS ? "series-s" : "series-x"},
            {"skip_intro", s.skipIntro}, {"theme", s.theme}, {"layout", toJson(s.layout)}};
}
static bool read(const fs::path &file, Setup &s) {
    const Json j = Json::parse(readOrEmpty(file, 16 << 20), nullptr, false);
    if (!j.is_object() || !j.contains("name") || !j["name"].is_string()) return false;
    s.name = j["name"];
    if (j.contains("settings") && j["settings"].is_object()) for (auto &[k, v] : j["settings"].items()) if (v.is_string()) s.settings[k] = v;
    if (j.contains("mods") && j["mods"].is_object()) s.mods = j["mods"];
    s.seriesS = j.contains("console") && j["console"] == "series-s";
    s.skipIntro = j.contains("skip_intro") && j["skip_intro"] == true;
    if (j.contains("theme") && j["theme"].is_string()) s.theme = j["theme"];
    s.layout = layoutFrom(j.value("layout", Json()));
    return true;
}
static fs::path folder(const Paths &p, const std::string &id) {
    if (innerPath(id) != id || id.find('/') != std::string::npos || id[0] == '.') throw Fail("That slot does not exist.");
    return home(p) / path8(id);
}

std::vector<Slot> slots(const Paths &p) {
    std::vector<Slot> out;
    std::error_code ec;
    for (fs::directory_iterator it(home(p), ec), end; !ec && it != end; it.increment(ec)) {
        Slot s;
        s.id = text(it->path().filename());
        if (startsWith(s.id, ".") || !it->is_directory(ec)) continue;
        // A damaged one is shown, so that it can be seen and deleted.
        if (!read(it->path() / "slot.json", s.setup)) s.setup.name = s.id + " (damaged)";
        s.when = timeText(it->path() / "slot.json");
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](auto &a, auto &b) { return lower(a.setup.name) < lower(b.setup.name); });
    return out;
}

Setup currentSetup(const Config &c, const GameSettings &s, const State &st) {
    Setup out;
    out.settings = s.all(), out.mods = st.choices();
    out.seriesS = c.start.seriesS, out.skipIntro = c.start.skipIntro;
    out.theme = writeTheme(c.theme, "Slot"), out.layout = c.layout;
    return out;
}

std::string keepSlot(const Paths &p, const Setup &given, const Theme &theme, const std::string &wanted) {
    Setup s = given;
    s.name = cleanName(s.name);
    std::string id = wanted;
    std::error_code ec;
    if (id.empty()) {
        if (slots(p).size() >= kMostSlots) throw Fail("100 slots is the most. Delete one first.");
        const std::string base = slug(s.name);
        id = base;
        for (int n = 2; fs::exists(home(p) / path8(id), ec); n++) id = base + "-" + std::to_string(n);
    }
    const fs::path dir = folder(p, id);
    for (auto *file : {&theme.picture, &theme.font}) {
        if (file->empty()) continue;
        const fs::path from = path8(*file), to = dir / from.filename();
        std::string data;
        if (!fs::equivalent(from, to, ec) && readFile(from, data, 200u << 20)) writeWhole(to, data);
    }
    writeWhole(dir / "slot.json", toJson(s).dump(2) + "\n");
    return id;
}
void renameSlot(const Paths &p, const std::string &id, const std::string &name) {
    Setup s;
    if (!read(folder(p, id) / "slot.json", s)) throw Fail("That slot cannot be read.");
    s.name = cleanName(name);
    writeWhole(folder(p, id) / "slot.json", toJson(s).dump(2) + "\n");
}
std::string copySlot(const Paths &p, const std::string &id) {
    Setup s;
    if (!read(folder(p, id) / "slot.json", s)) throw Fail("That slot cannot be read.");
    s.name = s.name.substr(0, 70) + " copy";
    if (!isUtf8(s.name)) s.name = "Copy";
    Theme t;
    try { t = readTheme(s.theme, folder(p, id)); } catch (const Fail &) {}
    return keepSlot(p, s, t);
}
void deleteSlot(const Paths &p, const std::string &id) {
    std::error_code ec;
    const fs::path dir = folder(p, id);
    // Only what a slot is made of: a folder with anything else in it stays.
    for (auto &f : filesIn(dir)) if (f.find('/') == std::string::npos) fs::remove(dir / path8(f), ec);
    fs::remove(dir, ec);
    if (fs::exists(dir / "slot.json", ec)) throw Fail("The slot could not be deleted.");
}

std::vector<std::string> useSlot(const Paths &p, const std::string &id, Config &c, GameSettings &g, State &st, const Packs &packs) {
    Setup s;
    if (!read(folder(p, id) / "slot.json", s)) throw Fail("That slot is damaged.");
    std::vector<std::string> gone;
    // Mods that are not there any more would only be problems in the list.
    if (s.mods.contains("on") && s.mods["on"].is_array()) {
        Json on = Json::array();
        for (auto &m : s.mods["on"]) if (m.is_string()) { if (packs.find(m)) on.push_back(m); else gone.push_back(m); }
        s.mods["on"] = on;
    }
    if (s.mods.contains("sky") && s.mods["sky"].is_string() && !packs.find(s.mods["sky"])) s.mods["sky"] = nullptr;
    g.put(s.settings, true, true);
    st.setChoices(s.mods);
    c.start.seriesS = s.seriesS, c.start.skipIntro = s.skipIntro, c.layout = s.layout, c.slot = id;
    try { if (!s.theme.empty()) c.theme = readTheme(s.theme, folder(p, id)); } catch (const Fail &) {}
    return gone;
}

const std::vector<Preset> &presets() {
    static const std::vector<Preset> list = {{"fastest", "Fastest", "As many frames as the card can give."},
                                             {"balanced", "Balanced", "A good picture that stays smooth."},
                                             {"best", "Best picture", "Everything up. For strong cards."}};
    return list;
}
Values presetValues(const std::string &id, const Card &card) {
    Values v;
    const bool small = card.memoryMb > 0 && card.memoryMb <= 6500, large = card.memoryMb >= 15000;
    const std::string level = id == "fastest" ? "low" : id == "balanced" ? "medium" : large ? "ultra" : "high";
    for (const char *k : {"global_illumination_quality", "reflection_quality", "directional_shadow_quality", "volumetrics_quality", "local_shadow_quality",
                          "particle_quality", "water_quality", "tree_quality", "hair_simulation_quality", "lighting_quality"}) v[k] = level;
    v["rt_directional_shadows"] = id == "best" ? level : "low";
    v["upscaler"] = card.maker == Maker::Nvidia ? "dlss" : card.maker == Maker::Intel ? "xess" : card.maker == Maker::Amd ? "fsr" : "dittosr";
    v["upscaler_mode"] = id == "fastest" ? "ultra performance" : id == "balanced" ? "balanced" : "quality";
    v["texture_detail"] = small ? "2 levels down" : id == "fastest" ? "1 level down" : card.memoryMb && card.memoryMb < 9000 ? "1 level down" : "full";
    v["draw_scale"] = id == "fastest" ? "70%" : id == "balanced" ? "100%" : "120%";
    if (card.maker == Maker::Nvidia) v["reflex"] = "on";
    if (card.maker == Maker::Amd) v["antilag2"] = "on";
    return v;
}
