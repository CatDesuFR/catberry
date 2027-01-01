// Keys for the tools that need one. `catberry key TOOL NAME#CODE` signs one
// for a single account; `catberry activate KEY` checks it with the public key
// built in here. The signing key never leaves the developer's PC.
#pragma once

#include <filesystem>
#include <string>

// chablis and olive.
bool needsKey(const std::string &tool);
std::filesystem::path signingKeyFile();

// The parts, with the keys given (tested directly).
std::string makeKey(const std::string &seed, const std::string &tool, const std::string &id);
// The tool the key opens for this account, "" when it isn't one of its keys.
std::string keyOpens(const std::string &publicKey, const std::string &key, const std::string &id);
bool validId(const std::string &id);
bool activateWith(const std::string &publicKey, const std::filesystem::path &dir, const std::string &key, std::string &tool, std::string &error);
bool activatedWith(const std::string &publicKey, const std::filesystem::path &dir, const std::string &tool);

// With the real keys and the logged-in account.
bool createKey(const std::string &tool, const std::string &id, std::string &key, std::string &error);
bool activateKey(const std::string &key, std::string &tool, std::string &error);
// Whether `tool` may be installed and opened now; `why` says what to do if not.
bool mayUse(const std::string &tool, std::string &why);
