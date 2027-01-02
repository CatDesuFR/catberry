#include "config.h"

#include <algorithm>

Json toJson(const Layout &l) { return {{"side", l.side}, {"order", l.order}, {"hidden", l.hidden}}; }
Layout layoutFrom(const Json &j) {
    Layout l;
    if (!j.is_object()) return l;
    if (j.contains("side") && (j["side"] == "right" || j["side"] == "top")) l.side = j["side"];
    for (auto [key, to] : {std::pair<const char *, std::vector<std::string> *>{"order", &l.order}, {"hidden", &l.hidden}})
        if (j.contains(key) && j[key].is_array())
            for (auto &v : j[key]) if (v.is_string() && to->size() < 40) to->push_back(v);
    return l;
}

std::vector<std::string> words(const std::string &line) {
    std::vector<std::string> out;
    std::string now;
    bool any = false;
    char quote = 0;
    for (char c : line) {
        if (quote) { if (c == quote) quote = 0; else now += c; }
        else if (c == '"' || c == '\'') quote = c, any = true;
        else if (c == ' ' || c == '\t') { if (any) out.push_back(now), now.clear(), any = false; }
        else now += c, any = true;
    }
    if (quote) throw Fail("A quotation mark is missing in the start options.");
    if (any) out.push_back(now);
    return out;
}

static fs::path oldConfig() {
#ifdef _WIN32
    return env("LOCALAPPDATA") / "LarpCity Launcher" / "config.json";
#else
    const fs::path data = env("XDG_DATA_HOME");
    return (data.empty() ? env("HOME") / ".local" / "share" : data) / "larpcity-launcher" / "config.json";
#endif
}

Config loadConfig(const Paths &p) {
    Config c;
    std::error_code ec;
    const fs::path file = p.own / "config.json";
    if (!fs::exists(file, ec)) {
        const Json old = Json::parse(readOrEmpty(oldConfig(), 4 << 20), nullptr, false);
        if (old.is_object()) {
            auto str = [&](const char *k) { return old.contains(k) && old[k].is_string() ? old[k].get<std::string>() : std::string(); };
            c.game = str("game_dir"), c.start.seriesS = str("profile") == "SeriesS";
            c.start.skipIntro = false;
        }
        return c;
    }
    const Json j = Json::parse(readOrEmpty(file, 4 << 20), nullptr, false);
    if (!j.is_object()) throw Fail(text(file) + " is damaged. Move it away and Olive begins with a new one.");
    auto str = [&](const char *k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string(); };
    auto yes = [&](const char *k, bool usual) { return j.contains(k) && j[k].is_boolean() ? j[k].get<bool>() : usual; };
    auto num = [&](const char *k, int usual, int lo, int hi) { return j.contains(k) && j[k].is_number_integer() ? std::clamp(j[k].get<int>(), lo, hi) : usual; };
    c.game = str("game"), c.slot = str("slot"), c.moreText = str("start_options");
    c.start.seriesS = str("console") == "series-s", c.start.skipIntro = yes("skip_intro", false);
    try { c.start.more = words(c.moreText); } catch (const Fail &) { c.moreText.clear(); }
    c.licencesSeen = yes("licences_seen", false), c.minimise = yes("minimise", true);
    c.width = num("width", c.width, 640, 8000), c.height = num("height", c.height, 420, 8000);
    c.layout = layoutFrom(j.value("layout", Json()));
    try { if (!str("theme").empty()) c.theme = readTheme(str("theme"), p.own / "look"); } catch (const Fail &) {}
    return c;
}

void saveConfig(const Paths &p, const Config &c) {
    Theme t = c.theme;
    // A picture or font from anywhere is copied, so that it stays when the original goes.
    std::error_code ec;
    for (auto *file : {&t.picture, &t.font}) {
        if (file->empty()) continue;
        const fs::path from = path8(*file), to = p.own / "look" / from.filename();
        if (!fs::equivalent(from, to, ec)) {
            std::string data;
            if (!readFile(from, data, 200u << 20)) { file->clear(); continue; }
            writeWhole(to, data);
        }
    }
    const Json j = {{"format", 1}, {"game", c.game}, {"console", c.start.seriesS ? "series-s" : "series-x"}, {"skip_intro", c.start.skipIntro},
                    {"start_options", c.moreText}, {"slot", c.slot}, {"licences_seen", c.licencesSeen}, {"minimise", c.minimise}, {"width", c.width}, {"height", c.height},
                    {"theme", writeTheme(t, "Mine")}, {"layout", toJson(c.layout)}};
    writeWhole(p.own / "config.json", j.dump(2) + "\n");
}
