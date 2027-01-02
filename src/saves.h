// Copies of the game's saves, in the same files as the engine makes them by itself.
#pragma once

#include "paths.h"

struct SaveCopy {
    fs::path file;
    std::string when, by;  // by: "the game", "you", "before putting back"
    uint64_t size = 0;
};
bool hasSaves(const Paths &p, const std::string &titleId);
std::vector<SaveCopy> saveCopies(const Paths &p);  // newest first
fs::path copySaves(const Paths &p, const std::string &titleId, const std::string &why = "");
// Puts a copy back. What is there now is copied first.
void restoreSaves(const Paths &p, const std::string &titleId, const fs::path &copy);
