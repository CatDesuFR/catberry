// Local accounts for Chablis. register stores a salted PBKDF2-HMAC-SHA256 hash
// of the password under paths.data — never the password, never anything
// reversible. login verifies and remembers the signed-in user. This is a local
// check on this machine, not a server account.
#pragma once

#include "paths.h"

#include <string>

// Creates an account. Fails on a bad username, an empty password, or a name
// already taken (error says which).
bool registerAccount(const Paths &paths, const std::string &username, const std::string &password, std::string &error);

// True when the username exists and the password matches its stored hash.
bool verifyAccount(const Paths &paths, const std::string &username, const std::string &password);

// Verifies, then remembers the signed-in user under paths.data. error is set
// (and false returned) when the username or password is wrong.
bool loginAccount(const Paths &paths, const std::string &username, const std::string &password, std::string &error);

// The signed-in username, or "" when nobody is signed in.
std::string currentUser(const Paths &paths);
void logout(const Paths &paths);
