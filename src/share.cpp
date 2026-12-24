#include "share.h"

#include "base64.h"
#include "safejson.h"
#include "sky.h"
#include "theme.h"

#include <algorithm>
#include <set>

using nlohmann::json;

namespace {
const std::string kPrefix = "chablis:";

bool plainName(const std::string &s) {
    return !s.empty() && s.size() <= 64 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos;
}
bool sharedSky(const std::string &s) { return s.empty() || (s.rfind("builtin:", 0) == 0 && plainName(s.substr(8))); }
const char *onOff(bool b) { return b ? "on" : "off"; }
} // namespace

std::string exportString(const Settings &s) {
    json j = {{"fps", s.fps}, {"flags", s.flags}, {"closeOnLeave", s.closeOnLeave}};
    if (sharedSky(s.sky)) j["sky"] = s.sky;
    if (plainName(s.theme)) j["theme"] = s.theme;
    return kPrefix + "1:" + toBase64(j.dump(-1, ' ', false, json::error_handler_t::replace));
}

bool readString(const std::string &given, const Settings &now, std::vector<Change> &changes,
                std::vector<std::string> &notes, std::string &error) {
    changes.clear();
    notes.clear();
    error.clear();
    if (given.size() > kMaxString) { error = "That string is too long to be from Chablis."; return false; }
    std::string text = given;
    text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char c) { return std::isspace(c); }), text.end());
    if (text.rfind(kPrefix, 0) != 0) { error = "That isn't a Chablis string. It should start with \"chablis:\"."; return false; }
    if (text.rfind(kPrefix + "1:", 0) != 0) { error = "That string is from a newer Chablis. Update Chablis, then try again."; return false; }
    std::string bytes;
    json j;
    if (fromBase64(text.substr(kPrefix.size() + 2), bytes)) j = parseUntrusted(bytes);
    if (!j.is_object()) { error = "That string is damaged or incomplete. Copy it again."; return false; }

    auto add = [&](const std::string &key, const std::string &before, const std::string &after) {
        if (before != after) changes.push_back({key, before, after, true});
    };
    std::set<std::string> known = {"fps", "flags", "sky", "theme", "closeOnLeave"};
    for (auto &[key, v] : j.items()) {
        if (!known.count(key)) notes.push_back("Left out a setting this version doesn't know.");
        else if (key == "fps") {
            if (v.is_number_integer() && v >= kMinFps && v <= kMaxFps) add(key, std::to_string(now.fps), std::to_string(v.get<int>()));
            else notes.push_back("Left out the frame rate cap: it isn't a value Roblox accepts.");
        } else if (key == "closeOnLeave") {
            if (v.is_boolean()) add(key, onOff(now.closeOnLeave), onOff(v));
            else notes.push_back("Left out \"close on leave\": bad value.");
        } else if (key == "sky") {
            if (v.is_string() && sharedSky(v) && !v.get<std::string>().empty() && !knownSky(v.get<std::string>().substr(8)))
                notes.push_back("Left out the sky: this Chablis doesn't have it.");
            else if (v.is_string() && sharedSky(v)) add(key, now.sky, v);
            else notes.push_back("Left out the sky: only built-in skies can be shared.");
        } else if (key == "theme") {
            auto &all = builtinThemes();
            if (v.is_string() && plainName(v) && std::none_of(all.begin(), all.end(), [&](const BuiltinTheme &t) { return v == t.id; }))
                notes.push_back("Left out the theme: this Chablis doesn't have it.");
            else if (v.is_string() && plainName(v)) add(key, now.theme, v);
            else notes.push_back("Left out the theme: only built-in themes can be shared.");
        } else if (v.is_object()) {
            for (auto &[name, value] : v.items()) {
                std::string why;
                if (!value.is_string()) notes.push_back("Left out a flag with a bad value.");
                else if (!checkFlag(name, value, why)) notes.push_back(why);
                else {
                    auto it = now.flags.find(name);
                    add("flag:" + name, it == now.flags.end() ? "" : it->second, value);
                }
            }
            for (auto &[name, value] : now.flags)
                if (!v.contains(name)) add("flag:" + name, value, "");
        }
    }
    return true;
}

Settings applyTicked(Settings s, const std::vector<Change> &changes) {
    for (auto &c : changes) {
        if (!c.ticked) continue;
        if (c.key == "fps") s.fps = std::stoi(c.after);
        else if (c.key == "sky") s.sky = c.after;
        else if (c.key == "theme") s.theme = c.after;
        else if (c.key == "closeOnLeave") s.closeOnLeave = c.after == "on";
        else if (c.key.rfind("flag:", 0) == 0) {
            if (c.after.empty()) s.flags.erase(c.key.substr(5));
            else s.flags[c.key.substr(5)] = c.after;
        }
    }
    return s;
}

std::vector<std::string> conflicts(const Settings &s) {
    std::vector<std::string> out;
    auto on = [&](const char *f) { auto it = s.flags.find(f); return it != s.flags.end() && it->second == "true"; };
    if (!s.sky.empty() && on("FFlagDebugSkyGray")) out.push_back("The grey sky flag (FFlagDebugSkyGray) hides your custom sky.");
    if (on("FFlagDebugGraphicsPreferVulkan") + on("FFlagDebugGraphicsPreferOpenGL") + on("FFlagDebugGraphicsPreferD3D11") > 1)
        out.push_back("More than one graphics flag is on. Pick one of Vulkan, OpenGL and Direct3D 11.");
    if (s.flags.count("DFIntTextureQualityOverride") && !on("DFFlagTextureQualityOverrideEnabled"))
        out.push_back("Texture quality needs DFFlagTextureQualityOverrideEnabled turned on too.");
    return out;
}
