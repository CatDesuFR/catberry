// Where Sober and Chablis keep their files.
#pragma once

#include "files.h"

struct Paths {
    fs::path soberConfig;   // config.json
    fs::path overlay;       // files here replace the app's own assets
    fs::path apk;           // Roblox's base.apk
    fs::path basicSettings; // GlobalBasicSettings_13.xml
    fs::path data;          // Chablis's own folder
    fs::path backups() const { return data / "backups"; }
};

Paths findPaths(const fs::path &home);
