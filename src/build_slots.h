#pragma once

#include "preset.h"
#include "settings.h"

#include <string>
#include <vector>

// A saved build can hold at most this many entries on this device.
inline constexpr int kMaxBuilds = 100;

struct BuildSlot {
    std::string name;
    std::string sound;   // Built-in ID or a local sound library filename.
    std::string placeId; // Optional Studio profile, for reference only.
    std::string game;    // Free-form classification label; may be empty.
    UniversalPreset look;
    Settings config;     // The full active settings captured with this save.
};

// Lightweight entry for the builds list (header only, no preset payload).
struct BuildMeta {
    std::string id;
    std::string name;
    std::string game;
    Settings config;     // For a list-row summary (fps, sky); from the header only.
};

// Lists saved builds in a stable order (by id), migrating any legacy slot files once.
std::vector<BuildMeta> listBuilds(const Paths &paths);

// Reads one build by id. A missing build returns false with an empty error;
// an unreadable one returns false with a message.
bool readBuild(const Paths &paths, const std::string &id, BuildSlot &build, std::string &error);

// Saves a build. An empty id creates a new build (and is filled in; fails past
// kMaxBuilds); a set id updates that build in place.
bool saveBuild(const Paths &paths, std::string &id, const BuildSlot &build,
               const std::string &sky, std::string &error);

// Deletes one build by id.
bool deleteBuild(const Paths &paths, const std::string &id, std::string &error);

// Renames a build in place, rewriting only the header. The encoded look payload,
// sound and config are preserved byte-for-byte. A missing build fails with an
// empty error; an invalid name fails with a message.
bool renameBuild(const Paths &paths, const std::string &id, const std::string &name, std::string &error);
