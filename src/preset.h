#pragma once

#include "paths.h"

#include <vector>

// A validated Universal Preset. Import can inspect it before changing local files.
class UniversalPreset {
public:
    bool read(const fs::path &file, std::string &error);
    std::string summary() const;
    bool apply(const Paths &paths, std::string &savedSky, std::string &message) const;

private:
    enum class Sky : unsigned char { Default, Builtin, Panorama, Faces };
    struct Texture { std::string id, bytes; };
    Sky sky_ = Sky::Default;
    std::string builtin_;
    std::vector<std::string> pictures_;
    std::vector<Texture> textures_;
    bool valid_ = false;

    friend bool exportPreset(const Paths &, const std::string &, const fs::path &, std::string &);
};

// Export the chosen sky and the current Chablis replacements for supported slots.
bool exportPreset(const Paths &paths, const std::string &sky, const fs::path &file, std::string &error);
