#pragma once

#include "paths.h"

#include <vector>

struct PlaceSoundProfile {
    std::string name;
    std::string placeId;
    std::string assetId;
    std::string shootAssetId = {};
    std::string reloadAssetId = {};
    std::string equipAssetId = {};
    std::string killAssetId = {};

    bool operator==(const PlaceSoundProfile &other) const {
        return name == other.name && placeId == other.placeId && assetId == other.assetId &&
               shootAssetId == other.shootAssetId && reloadAssetId == other.reloadAssetId &&
               equipAssetId == other.equipAssetId && killAssetId == other.killAssetId;
    }
};

using PlaceSounds = std::vector<PlaceSoundProfile>;

// Validate a draft and normalize its decimal IDs. Output changes on success.
bool makePlaceSoundProfile(PlaceSoundProfile draft, PlaceSoundProfile &profile, std::string &error);
bool loadPlaceSounds(const Paths &paths, PlaceSounds &profiles, std::string &error);
// Refuse to overwrite changes made since the editor loaded its snapshot.
bool savePlaceSounds(const Paths &paths, const PlaceSounds &previous, const PlaceSounds &profiles,
                     std::string &error);
bool makePlaceSoundModule(const PlaceSounds &profiles, std::string &script, std::string &error);
