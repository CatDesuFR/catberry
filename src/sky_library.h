#pragma once

#include "paths.h"

#include <vector>

struct LocalSky {
    std::string name;
    fs::path folder;

    std::string choice() const { return "folder:" + folder.string(); }
};

// Both editions keep the same list of folder references in Chablis's shared data.
bool readLocalSkies(const Paths &paths, std::vector<LocalSky> &skies, std::string &message);
// In batch mode, validate all immediate subfolders before adding any of them.
bool registerLocalSkies(const Paths &paths, const fs::path &folder, bool batch,
                        std::vector<LocalSky> &skies, std::string &choice, std::string &message);
bool unregisterLocalSky(const Paths &paths, const std::string &choice,
                        std::vector<LocalSky> &skies, std::string &message);
