#pragma once
#include "paths.h"
#include <string>
#include <vector>
struct AssetTarget { std::string id, title, about, apkPath; };
std::vector<AssetTarget> replaceableAssets();
const AssetTarget *findAsset(const std::string &id);
struct AssetReplacement { std::string apkPath, source; };
std::vector<AssetReplacement> loadReplacements(const Paths &paths);
bool replaceAsset(const Paths &paths, const std::string &apkPath, const fs::path &source, std::string &error);
bool removeReplacement(const Paths &paths, const std::string &apkPath, std::string &error);
bool removeAllAssets(const Paths &paths, std::string &error);
