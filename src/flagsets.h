// The user's own FastFlags: reading pasted flags, and flag sets saved by name.
#pragma once

#include "flags.h"

// Reads flags as JSON ({"Name": "value"}, the way other launchers share them)
// or one per line ("Name = value"). Flags Chablis won't set are left out and
// named in `notes`. False, with `error`, when there is nothing usable.
bool readFlagText(const std::string &text, Flags &flags, std::vector<std::string> &notes, std::string &error);
std::string flagsToJson(const Flags &flags);

using FlagSets = std::map<std::string, Flags>;
FlagSets loadFlagSets(const Paths &paths);
// Saves `flags` under `name`, replacing a set with the same name.
bool saveFlagSet(const Paths &paths, const std::string &name, const Flags &flags, std::string &error);
bool removeFlagSet(const Paths &paths, const std::string &name, std::string &error);
