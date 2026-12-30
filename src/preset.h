#pragma once

#include "paths.h"

#include <string_view>
#include <vector>

// A validated Universal Preset. Import can inspect it before changing local files.
class UniversalPreset {
public:
    bool read(const fs::path &file, std::string &error);
    std::string summary() const;
    bool apply(const Paths &paths, std::string &savedSky, std::string &message) const;

    // Local build slots wrap the same payload. Only they accept a private sky ID.
    bool decode(std::string_view bytes, std::string &error, bool local);
    static bool capture(const Paths &paths, const std::string &sky, std::string &bytes,
                        std::string &error, bool local);
    // Caller holds the overlay lock and has checked that Sober is closed.
    bool applyBuild(const Paths &paths, std::string &sky, std::string &message, bool rememberSky = false) const;

private:
    bool applyLocked(const Paths &paths, std::string &savedSky, std::string &message, bool build, bool rememberSky) const;
    enum class Sky : unsigned char { Default, Builtin, Panorama, Faces, Private };
    struct Texture { std::string id, bytes; };
    Sky sky_ = Sky::Default;
    std::string builtin_;
    std::vector<std::string> pictures_;
    std::vector<Texture> textures_;
    bool valid_ = false;

};

// Export the chosen sky and the current Chablis replacements for supported slots.
bool exportPreset(const Paths &paths, const std::string &sky, const fs::path &file, std::string &error);
