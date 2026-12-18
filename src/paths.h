#pragma once
#include <string>

// Where spotifyao keeps its own data and the songs it imports.
struct Paths {
    std::string data;  // edits.json, playlists.json, settings.json, setup.json, covers/, tools/
    std::string music; // imported and downloaded songs; never deleted by spotifyao
};

Paths defaultPaths();
std::string homeDir();
