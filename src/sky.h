// Custom skies: six faces, converted to the format of the installed Roblox and
// put in Sober's asset overlay. Shows in games that use Roblox's default sky.
#pragma once

#include "ktx.h"
#include "paths.h"

#include <array>

enum class SkyResult { Applied, UnknownFormat, BadImage, Failed };

extern const std::array<const char *, 6> kFaces;  // ft bk lf rt up dn

struct BuiltinSky { std::string id, title; fs::path folder; };
std::vector<BuiltinSky> builtinSkies();
// A file that comes with Chablis ("logo.png"); empty if it is missing.
fs::path assetFile(const std::string &name);
bool knownSky(const std::string &id);

#ifdef CHABLIS_PRIVATE
struct PrivateSky {
    const char *id;
    const char *title;
    const char *folder;  // Relative to privateAssetFolder().
};
extern const std::array<PrivateSky, 3> kPrivateSkies;
const PrivateSky *findPrivateSky(const std::string &id);
fs::path privateAssetFolder();
fs::path privateSkyFolder(const PrivateSky &sky);
#endif

// `sky` as in Settings::sky. An empty one removes the custom sky.
SkyResult applySky(const Paths &paths, const std::string &sky, std::string &message);
// Takes Chablis's sky out, and puts back a sky mod that was there before. Does
// nothing (and succeeds) when the files aren't Chablis's. False, with the state
// kept for a retry, when a sky mod that was there before can't be restored.
bool removeSky(const Paths &paths);
// Whether the sky must be applied again: Roblox, the choice or its pictures changed.
bool skyOutdated(const Paths &paths, const std::string &sky);
// Resolve exactly one regular picture per face, in kFaces order.
bool skyFaceFiles(const fs::path &source, std::array<fs::path, 6> &files, std::string &message);
// Six faces from a folder, or cut from one panorama. False with `message`.
bool loadFaces(const fs::path &source, std::array<Image, 6> &faces, std::string &message);
Image faceFromPanorama(const Image &panorama, int face, int size);
