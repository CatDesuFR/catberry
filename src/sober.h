// Changing Sober's own settings files. Only the value asked for changes:
// comments, order and keys Chablis does not know are kept.
#pragma once

#include "paths.h"

#include <map>
#include <string>

using Flags = std::map<std::string, std::string>;

constexpr int kMinFps = 1;
constexpr int kMaxFps = 240;  // Roblox holds the game at 240 whatever the file says (devforum.roblox.com/t/4451048)

// The FastFlags in Sober's config. False (with `error`) if it can't be read.
bool readFlags(const Paths &paths, Flags &flags, std::string &error);
// Replaces the FastFlags in Sober's config with `flags`.
bool setFlags(const Paths &paths, const Flags &flags, std::string &error);
// Reads Sober's "close when you leave a game" switch; `otherwise` if it isn't there.
bool readCloseOnLeave(const Paths &paths, bool otherwise);
// Sober's own "close when you leave a game" switch.
bool setCloseOnLeave(const Paths &paths, bool on, std::string &error);
bool unsetCloseOnLeave(const Paths &paths, std::string &error);
// Roblox's frame rate cap; 0 if it can't be read.
int readFpsCap(const Paths &paths);
bool setFpsCap(const Paths &paths, int fps, std::string &error);
// Puts back the cap written in `backup`, exactly as it was there.
bool restoreFpsCap(const Paths &paths, const fs::path &backup, std::string &error);
