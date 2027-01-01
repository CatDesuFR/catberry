// Chablis's own settings, stored in settings.json.
#pragma once

#include "flags.h"
#include "json.hpp"

inline constexpr int kFpsPresets[] = {30, 60, 75, 90, 120, 144, 165, 180, 200, kMaxFps};

struct Settings {
    int fps = kMaxFps;
    Flags flags;
    std::string sky;                  // "" | "builtin:<id>" | "folder:<path>" | "image:<path>"
    std::string theme = "white-wine"; // a built-in name, or the path of a .css file
    std::vector<std::string> packs;   // gallery ids the user saved
    bool closeOnLeave = true;
    bool unlicensed = false;          // show packs with no stated licence
};

// Serialize/deserialize just the settings fields (no file I/O). settingsFromJson
// applies the same validation as loadSettings; a non-object yields the defaults.
nlohmann::json settingsToJson(const Settings &s);
Settings settingsFromJson(const nlohmann::json &j);

// Missing or damaged files give the defaults; bad values are dropped.
// `note`, if given, says what the user should know (a damaged file, flags left out).
Settings loadSettings(const Paths &paths, std::string *note = nullptr);
bool saveSettings(const Paths &paths, const Settings &settings);
// Read or change just the saved sky without repairing or replacing unrelated keys.
bool readSavedSky(const Paths &paths, std::string &sky, std::string &error);
bool setSavedSky(const Paths &paths, const std::string &sky, std::string &error);
// Clears only the saved sky so the next launch won't reapply it.
bool clearSavedSky(const Paths &paths, std::string &error);
