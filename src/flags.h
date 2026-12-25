// What Chablis knows about FastFlags: which ones Roblox honours, which ones it
// ignores, and which ones Chablis refuses because people use them to cheat.
#pragma once

#include "sober.h"

#include <vector>

enum class FlagState { Works, Ignored, Blocked };

struct FlagInfo {
    const char *name;
    const char *about;   // one plain sentence
    bool isSwitch;       // true/false, or a number from lo to hi
    int lo, hi;
    const char *suggest; // the suggested value, or nullptr
};

struct Preset {
    const char *name;
    const char *about;
    Flags flags;
};

// Roblox's allowlist, published 2025-09-29.
const std::vector<FlagInfo> &knownFlags();
const FlagInfo *findFlag(const std::string &name);
const std::vector<Preset> &presets();

// A setting in plain words, made of one or more flags.
struct FlagOption { std::string name; Flags flags; };
struct FlagSetting {
    const char *group, *title, *about;
    bool isSwitch;                    // two options: off (Roblox's own choice) and on
    std::vector<std::string> names;   // every flag it uses
    std::vector<FlagOption> options;  // the first is Roblox's own choice: no flags
};
const std::vector<FlagSetting> &flagSettings();
// The option these flags match, or -1 when they match none.
int chosen(const FlagSetting &setting, const Flags &flags);
void choose(const FlagSetting &setting, size_t option, Flags &flags);

FlagState flagState(const std::string &name);
// Why a flag is blocked ("" if it isn't).
std::string blockedReason(const std::string &name);
// Whether Chablis accepts this flag and value; `error` says why not.
bool checkFlag(const std::string &name, const std::string &value, std::string &error);
