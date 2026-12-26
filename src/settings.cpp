#include "settings.h"

#include "json.hpp"

using nlohmann::json;

namespace {
// Start from what Sober already has.
Settings fromSober(const Paths &paths, std::string &note) {
    Settings s;
    std::string error, left;
    Flags have;
    if (readFlags(paths, have, error))
        for (auto &[n, v] : have) {
            if (n == "FFlagExample") continue;
            if (checkFlag(n, v, error)) s.flags[n] = v;
            else left += (left.empty() ? "" : ", ") + n;
        }
    s.closeOnLeave = readCloseOnLeave(paths, s.closeOnLeave);
    if (!left.empty()) note += std::string(note.empty() ? "" : " ") + "Chablis won't keep these flags from Sober: " + left + ".";
    return s;
}
} // namespace

Settings loadSettings(const Paths &paths, std::string *noteOut) {
    Settings s;
    std::string ignored, &note = noteOut ? *noteOut : ignored;
    note.clear();
    fs::path file = paths.data / "settings.json";
    std::string text, error;
    std::error_code there;
    if (!fs::exists(file, there)) return fromSober(paths, note);
    readFile(file, text, 4 << 20);
    json j = json::parse(text, nullptr, false);
    if (!j.is_object()) {
        std::error_code ec;
        fs::rename(file, paths.data / "settings.json.damaged", ec);
        note = "Your Chablis settings were damaged, so Chablis started again from Sober's. The old file is settings.json.damaged in " + paths.data.string() + ".";
        return fromSober(paths, note);
    }
    auto flag = [&](const char *key, bool &to) { if (j.contains(key) && j[key].is_boolean()) to = j[key]; };
    auto str = [&](const char *key, std::string &to) { if (j.contains(key) && j[key].is_string()) to = j[key]; };
    if (j.contains("fps") && j["fps"].is_number_integer()) {
        long long n = j["fps"];
        if (n >= kMinFps && n <= kMaxFps) s.fps = int(n);
    }
    if (j.contains("flags") && j["flags"].is_object())
        for (auto &[n, v] : j["flags"].items())
            if (v.is_string() && checkFlag(n, v, error)) s.flags[n] = v;
    if (j.contains("packs") && j["packs"].is_array())
        for (auto &p : j["packs"]) if (p.is_string()) s.packs.push_back(p);
    str("sky", s.sky);
    str("theme", s.theme);
    flag("closeOnLeave", s.closeOnLeave);
    flag("unlicensed", s.unlicensed);
    return s;
}

bool clearSavedSky(const Paths &paths, std::string &error) {
    fs::path file = paths.data / "settings.json";
    std::error_code ec;
    if (!fs::exists(file, ec) && !ec) return true;
    std::string text;
    if (readFile(file, text, 4 << 20)) {
        json j = json::parse(text, nullptr, false);
        if (j.is_object()) {
            if (!j.contains("sky") || j["sky"] == "") return true;
            j["sky"] = "";
            if (writeFile(file, j.dump(2, ' ', false, json::error_handler_t::replace) + "\n")) return true;
        }
    }
    error = "Couldn't clear the saved sky in " + file.string() + ".";
    return false;
}

bool saveSettings(const Paths &paths, const Settings &s) {
    json j = {{"fps", s.fps}, {"flags", s.flags}, {"sky", s.sky}, {"theme", s.theme}, {"packs", s.packs},
              {"closeOnLeave", s.closeOnLeave}, {"unlicensed", s.unlicensed}};
    return writeFile(paths.data / "settings.json", j.dump(2, ' ', false, json::error_handler_t::replace) + "\n");
}
