#pragma once

#include "../src/paths.h"

#include <string_view>
#include <vector>

// The library stores copies in Chablis's data directory. Entries are filenames.
std::vector<fs::path> listSounds(const Paths &paths, std::string &error);
bool importSound(const Paths &paths, const fs::path &source, std::string &error);
fs::path librarySoundPath(const Paths &paths, const fs::path &name);
bool removeSound(const Paths &paths, const fs::path &name);

struct BundledSound {
    std::string id;
    std::string title;
    std::string category;  // Empty for the general starter sounds.
    std::string asset;
};

const std::vector<BundledSound> &bundledSoundCatalog();
const BundledSound *findBundledSound(std::string_view reference);
