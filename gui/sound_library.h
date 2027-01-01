#pragma once

#include "../src/paths.h"

#include <string_view>
#include <vector>

// The library stores copies in Chablis's data directory. Entries are filenames.
std::vector<fs::path> listSounds(const Paths &paths, std::string &error);
bool importSound(const Paths &paths, const fs::path &source, std::string &error);
fs::path librarySoundPath(const Paths &paths, const fs::path &name);
bool removeSound(const Paths &paths, const fs::path &name);
// Renames a library copy. Both names must be bare WAV/MP3/FLAC filenames; fails if
// the source is missing or the target name is already taken.
bool renameSound(const Paths &paths, const fs::path &from, const fs::path &to, std::string &error);

struct BundledSound {
    std::string id;
    std::string title;
    std::string category;  // Empty for the general starter sounds.
    std::string asset;
};

const std::vector<BundledSound> &bundledSoundCatalog();
const BundledSound *findBundledSound(std::string_view reference);
