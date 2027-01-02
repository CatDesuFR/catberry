// Where everything is.
#pragma once

#include "files.h"

struct Paths {
    fs::path own;       // Olive's own folder: config.json, slots, themes, downloads
    fs::path config;    // the file that names the engine's folder (also read by 0.3.0)
    fs::path engine;    // the edited engine: bin, linux, mods, controls.ini, options.ini
    fs::path data;      // <title id>/settings.ini, saves
    fs::path log;       // what the game wrote last
    fs::path variables; // launch.ini (Linux) or user.env (Windows): LARP_* set by hand
    fs::path mods() const { return engine / "mods"; }
    fs::path packs() const { return mods() / "packs"; }
    fs::path state() const { return mods() / "state.json"; }
    fs::path controls() const { return engine / "controls.ini"; }
    fs::path options() const { return engine / "options.ini"; }
    fs::path saveCopies() const { return engine / "save-backups"; }
    fs::path downloads() const { return own / "downloads"; }
    bool installed() const;
};

Paths findPaths();
// Uses another folder for the engine from now on.
Paths useEngine(const fs::path &dir);
fs::path exeDir();
// The file as it is called for the tests and the window: assets/<name>.
fs::path asset(const std::string &name);
