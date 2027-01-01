#include "settings.h"

#include "safejson.h"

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

nlohmann::json settingsToJson(const Settings &s) {
    return {{"fps", s.fps}, {"flags", s.flags}, {"sky", s.sky}, {"theme", s.theme},
            {"packs", s.packs}, {"closeOnLeave", s.closeOnLeave}, {"unlicensed", s.unlicensed}};
}

Settings settingsFromJson(const nlohmann::json &j) {
    Settings s;
    if (!j.is_object()) return s;
    std::string error;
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

Settings loadSettings(const Paths &paths, std::string *noteOut) {
    std::string ignored, &note = noteOut ? *noteOut : ignored;
    note.clear();
    fs::path file = paths.settingsDir() / "settings.json";
    std::string text;
    std::error_code there;
    if (!fs::exists(file, there)) return fromSober(paths, note);
    readFile(file, text, 4 << 20);
    json j = json::parse(text, nullptr, false);
    if (!j.is_object()) {
        std::error_code ec;
        fs::rename(file, paths.settingsDir() / "settings.json.damaged", ec);
        note = "Your Chablis settings were damaged, so Chablis started again from Sober's. The old file is settings.json.damaged in " + paths.settingsDir().string() + ".";
        return fromSober(paths, note);
    }
    return settingsFromJson(j);
}

namespace {
bool readSavedObject(const Paths &paths, json &j, std::string &error) {
    auto file = paths.settingsDir() / "settings.json";
    std::error_code ec;
    auto status = fs::symlink_status(file, ec);
    if (status.type() == fs::file_type::not_found) return true;
    std::string text;
    if (!ec && fs::is_regular_file(status) && readFile(file, text, 4 << 20)) {
        j = parseUntrusted(text);
        if (j.is_object()) return true;
    }
    error = "Couldn't read Chablis's saved settings. The file was left alone.";
    return false;
}
} // namespace

bool readSavedSky(const Paths &paths, std::string &sky, std::string &error) {
    json saved;
    if (!readSavedObject(paths, saved, error)) return false;
    auto it = saved.find("sky");
    if (it != saved.end() && !it->is_string()) {
        error = "The saved sky choice is invalid.";
        return false;
    }
    sky = it == saved.end() ? "" : it->get<std::string>();
    return true;
}

bool setSavedSky(const Paths &paths, const std::string &sky, std::string &error) {
    json saved;
    if (!readSavedObject(paths, saved, error)) return false;
    if (saved.is_null()) {
        if (sky.empty()) return true;
        std::string note;
        Settings initial = fromSober(paths, note);
        initial.sky = sky;
        if (saveSettings(paths, initial)) return true;
    } else {
        if ((!saved.contains("sky") && sky.empty()) || (saved.contains("sky") && saved["sky"] == sky)) return true;
        saved["sky"] = sky;
        std::error_code mk;
        fs::create_directories(paths.settingsDir(), mk);
        if (writeFile(paths.settingsDir() / "settings.json", saved.dump(2, ' ', false, json::error_handler_t::replace) + "\n")) return true;
    }
    error = "Couldn't write the saved sky choice.";
    return false;
}

bool clearSavedSky(const Paths &paths, std::string &error) {
    return setSavedSky(paths, "", error);
}

bool saveSettings(const Paths &paths, const Settings &s) {
    json saved;
    std::string error;
    if (!readSavedObject(paths, saved, error)) return false;
    saved.update(settingsToJson(s));
    std::error_code mk;
    fs::create_directories(paths.settingsDir(), mk);
    return writeFile(paths.settingsDir() / "settings.json", saved.dump(2, ' ', false, json::error_handler_t::replace) + "\n");
}
