#pragma once
// Putting spotifyao's launcher where Spotify's normal shortcut is, and taking it back out.
#include "spotify_find.h"

#include <string>
#include <vector>

struct SetupEnv {
    std::string home;                 // the user's home folder
    std::string dataDir;              // where setup.json (what setup changed) is kept
    std::string launcher;             // full path of catberry-spotifyao
    std::vector<std::string> appDirs; // Linux: where Spotify's own .desktop file may be
};

SetupEnv realSetupEnv();
// Spotify's desktop entry with every Exec= pointing at `<launcherPath> launch`, TryExec= dropped.
std::string makeDesktopEntry(const std::string &original, const std::string &launcherPath);
// Records everything it changes in setup.json; running it again first undoes the last run.
bool setupShortcuts(const Spotify &s, const SetupEnv &env);
// Puts back exactly what setupShortcuts changed. True if there was nothing to undo.
bool removeShortcuts(const SetupEnv &env);

int runSetup();
int runRemove();
