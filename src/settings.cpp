#include "settings.h"

#include "json.hpp"

using nlohmann::json;

Settings loadSettings(const Paths &paths) {
    Settings s;
    std::string text, error;
    if (!readFile(paths.data / "settings.json", text, 4 << 20)) {
        // First time: start from what Sober already has.
        Flags have;
        if (readFlags(paths, have, error))
            for (auto &[n, v] : have)
                if (n != "FFlagExample" && checkFlag(n, v, error)) s.flags[n] = v;
        s.closeOnLeave = readCloseOnLeave(paths, s.closeOnLeave);
        return s;
    }
    json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return s;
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

bool saveSettings(const Paths &paths, const Settings &s) {
    json j = {{"fps", s.fps}, {"flags", s.flags}, {"sky", s.sky}, {"theme", s.theme}, {"packs", s.packs},
              {"closeOnLeave", s.closeOnLeave}, {"unlicensed", s.unlicensed}};
    return writeFile(paths.data / "settings.json", j.dump(2, ' ', false, json::error_handler_t::replace) + "\n");
}
