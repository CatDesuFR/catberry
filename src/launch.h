// Applying the settings and starting Roblox through Sober.
#pragma once

#include "settings.h"

enum class LaunchResult { Started, NoSober, AlreadyRunning, Failed };

bool soberInstalled();
// `known` is false when it couldn't be checked.
bool soberRunning(bool *known = nullptr);
// Writes the settings to Sober's files. Only call it while Sober is closed.
// Things that can wait (Sober never opened yet) go to `notes`.
bool applySettings(const Paths &paths, const Settings &settings, std::vector<std::string> &notes, std::string &error);
LaunchResult launch(const Paths &paths, const Settings &settings, std::string &message);
// Puts Sober's flags, frame rate cap, sky and textures back as they were before Chablis.
bool undoAll(const Paths &paths, std::string &message);
// Clears the saved sky and restores the overlay assets Chablis tracks.
// skyCleared reports whether the sky choice was cleared even if recovery was partial.
bool restoreAllAssets(const Paths &paths, std::string &message, bool *skyCleared = nullptr);
// Texture replace/reset, refused while Roblox is open or its state can't be
// checked, so Chablis never changes Sober's files mid-game.
bool replaceAssetSafely(const Paths &paths, const std::string &apkPath, const fs::path &source, std::string &error);
bool removeReplacementSafely(const Paths &paths, const std::string &apkPath, std::string &error);
