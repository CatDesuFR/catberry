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

// `sky` as in Settings::sky. An empty one removes the custom sky.
SkyResult applySky(const Paths &paths, const std::string &sky, std::string &message);
void removeSky(const Paths &paths);
// Whether Roblox changed since the sky was applied, or the sky is another one.
bool skyOutdated(const Paths &paths, const std::string &sky);
// Six faces from a folder, or cut from one panorama. False with `message`.
bool loadFaces(const fs::path &source, std::array<Image, 6> &faces, std::string &message);
Image faceFromPanorama(const Image &panorama, int face, int size);
