#pragma once
#include "paths.h"
#include <functional>
#include <string>
#include <vector>
struct AssetTarget { std::string id, title, about, apkPath, game; };
std::vector<AssetTarget> replaceableAssets();
const AssetTarget *findAsset(const std::string &id);
// Whether an asset belongs in a build classified for `game`: a universal asset
// (empty game) matches every build; a tagged asset matches only its own game.
bool inGame(const AssetTarget &target, const std::string &game);
// The replaceable assets that belong in a build classified for `game`.
std::vector<AssetTarget> assetsForGame(const std::string &game);
struct AssetReplacement { std::string apkPath, source; };
std::vector<AssetReplacement> loadReplacements(const Paths &paths);
bool replaceAsset(const Paths &paths, const std::string &apkPath, const fs::path &source, std::string &error);
bool removeReplacement(const Paths &paths, const std::string &apkPath, std::string &error);
bool removeAllAssets(const Paths &paths, std::string &error);

bool loadReplacements(const Paths &paths, std::vector<AssetReplacement> &out, std::string &error);
bool validTexture(const std::string &bytes);
// Apply a group of replacements, then call finish to save the associated sky.
// On failure, roll back to the previous overlay and keep recovery information
// (and the supplied source files) if rollback itself fails.
bool replaceAssets(const Paths &paths, const std::vector<AssetReplacement> &replacements,
                   const std::function<bool(std::string &)> &finish, bool &keepSources, std::string &error,
                   bool resetMissing = false);
