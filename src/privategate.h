// A Chablis Private build carries a few access keys. Entering one unlocks the
// private area. Keys are checked by SHA-256, so the build holds only hashes,
// never the keys themselves.
#pragma once

#include "paths.h"

#include <string>
#include <vector>

// Whitespace stripped and upper-cased: the form a key is hashed in, so spacing
// and letter case don't matter when someone types it.
std::string canonicalKey(const std::string &typed);

// True if the typed key's SHA-256 is one of validHashes (hex, any letter case).
bool keyUnlocks(const std::string &typed, const std::vector<std::string> &validHashes);

// The key hashes compiled into this build: the private keys in a CHABLIS_PRIVATE
// build, empty otherwise.
const std::vector<std::string> &privateKeyHashes();
// True when this is a private build (it carries keys).
bool privateBuild();

// Remembers an accepted key's hash under paths.data, and reports it on load.
// The `...With` forms take the valid hashes so they can be tested directly.
bool unlockPrivateWith(const Paths &paths, const std::string &typed, const std::vector<std::string> &validHashes, std::string &error);
bool privateUnlockedWith(const Paths &paths, const std::vector<std::string> &validHashes);
bool unlockPrivate(const Paths &paths, const std::string &typed, std::string &error);
bool privateUnlocked(const Paths &paths);
void lockPrivate(const Paths &paths);

// The developer account (CatDesu), matched without regard to letter case. It
// gets Chablis Private without a key.
bool developerUser(const std::string &user);
// Records a developer unlock under paths (no key needed). privateUnlocked then
// reports it, whatever keys the build carries.
bool unlockDeveloper(const Paths &paths, std::string &error);
