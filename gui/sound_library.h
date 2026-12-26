#pragma once

#include "../src/paths.h"

#include <vector>

// The library stores copies in Chablis's data directory. Entries are filenames.
std::vector<fs::path> listSounds(const Paths &paths, std::string &error);
bool importSound(const Paths &paths, const fs::path &source, std::string &error);
fs::path librarySoundPath(const Paths &paths, const fs::path &name);
bool removeSound(const Paths &paths, const fs::path &name);
