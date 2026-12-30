// Where Sober and Chablis keep their files.
#pragma once

#include "files.h"

struct Paths {
    fs::path soberConfig;   // config.json
    fs::path overlay;       // files here replace the app's own assets
    fs::path apk;           // Roblox's base.apk
    fs::path basicSettings; // GlobalBasicSettings_13.xml
    fs::path data;          // Chablis's own folder
    fs::path profile;       // per-account folder for settings + unlock; empty = shared
    fs::path backups() const { return data / "backups"; }
    // Settings and the private unlock live per-account when signed in, otherwise
    // in the shared folder. Everything else (backups, overlay, accounts) stays shared.
    fs::path settingsDir() const { return profile.empty() ? data : profile; }
};

Paths findPaths(const fs::path &home);
