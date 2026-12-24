// Chablis's own settings, stored in settings.json.
#pragma once

#include "flags.h"

struct Settings {
    int fps = kMaxFps;
    Flags flags;
    std::string sky;                  // "" | "builtin:<id>" | "folder:<path>" | "image:<path>"
    std::string theme = "chablis-dark"; // a built-in name, or the path of a .css file
    std::vector<std::string> packs;   // gallery ids the user saved
    bool closeOnLeave = true;
    bool unlicensed = false;          // show packs with no stated licence
};

// Missing or damaged files give the defaults; bad values are dropped.
// `note`, if given, says what the user should know (a damaged file, flags left out).
Settings loadSettings(const Paths &paths, std::string *note = nullptr);
bool saveSettings(const Paths &paths, const Settings &settings);
