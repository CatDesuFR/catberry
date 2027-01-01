// The Catberry account, for the launcher, its window and Chablis alike. It is
// kept on this PC (no server) in the files Chablis made for it, so an account
// made in one works in the other. Passwords are stored as salted PBKDF2 hashes.
#pragma once

#include <filesystem>
#include <string>

// CATBERRY_ACCOUNTS points somewhere else, for the tests.
std::filesystem::path accountsDir();

bool registerAccount(const std::filesystem::path &dir, const std::string &user, const std::string &password, std::string &error);
bool loginAccount(const std::filesystem::path &dir, const std::string &user, const std::string &password, std::string &error);
void logoutAccount(const std::filesystem::path &dir);
// Who is logged in, "" for nobody.
std::string currentUser(const std::filesystem::path &dir);
// "alex#7F3K9QWX": the name and a code made from the account's random salt, so
// the same name registered on another PC is another account. "" if unknown.
std::string accountId(const std::filesystem::path &dir, const std::string &user);
// The developer, by name only: making keys also takes the signing key.
bool developerName(const std::string &user);

// Shared by the keys: 32 characters without I, L, O and U.
std::string base32(const std::string &bytes);
bool fromBase32(const std::string &text, std::string &bytes);
// Whole or not at all; only the user can read it.
bool writePrivateFile(const std::filesystem::path &file, const std::string &content);
bool readSmallFile(const std::filesystem::path &file, std::string &content);
