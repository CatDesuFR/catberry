#pragma once

#include "preset.h"

inline constexpr int kBuildSlots = 5;

struct BuildSlot {
    std::string name;
    std::string sound;   // Built-in ID or a local sound library filename.
    std::string placeId; // Optional Studio profile, for reference only.
    UniversalPreset look;
};

// Missing slots return false with an empty error.
bool readBuildSlot(const Paths &paths, int slot, BuildSlot &build, std::string &error);
bool saveBuildSlot(const Paths &paths, int slot, const BuildSlot &build,
                   const std::string &sky, std::string &error);
std::string buildSlotName(const Paths &paths, int slot);
