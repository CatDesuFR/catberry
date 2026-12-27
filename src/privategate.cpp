#include "privategate.h"

#include "sha256.h"
#include "files.h"

#include <cctype>

namespace {
fs::path unlockFile(const Paths &paths) { return paths.data / "private-unlock"; }

std::string lower(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

std::string canonicalKey(const std::string &typed) {
    std::string out;
    for (unsigned char c : typed)
        if (!std::isspace(c)) out.push_back(static_cast<char>(std::toupper(c)));
    return out;
}

bool keyUnlocks(const std::string &typed, const std::vector<std::string> &validHashes) {
    std::string h = sha256Hex(canonicalKey(typed));
    for (const auto &v : validHashes)
        if (lower(v) == h) return true;
    return false;
}

const std::vector<std::string> &privateKeyHashes() {
    static const std::vector<std::string> hashes = {
#ifdef CHABLIS_PRIVATE
#if __has_include("private-keys.inc")
#include "private-keys.inc"
#endif
#endif
    };
    return hashes;
}

bool privateBuild() {
#ifdef CHABLIS_PRIVATE
    return true;
#else
    return false;
#endif
}

bool unlockPrivateWith(const Paths &paths, const std::string &typed, const std::vector<std::string> &validHashes, std::string &error) {
    if (!keyUnlocks(typed, validHashes)) {
        error = "That key isn't recognised.";
        return false;
    }
    std::error_code ec;
    fs::create_directories(paths.data, ec);
    if (!writeFile(unlockFile(paths), sha256Hex(canonicalKey(typed)))) {
        error = "Couldn't save the unlock to " + paths.data.string() + ".";
        return false;
    }
    return true;
}

bool privateUnlockedWith(const Paths &paths, const std::vector<std::string> &validHashes) {
    std::string stored;
    if (!readFile(unlockFile(paths), stored)) return false;
    for (const auto &v : validHashes)
        if (lower(v) == stored) return true;
    return false;
}

bool unlockPrivate(const Paths &paths, const std::string &typed, std::string &error) {
    return unlockPrivateWith(paths, typed, privateKeyHashes(), error);
}

bool privateUnlocked(const Paths &paths) {
    return privateUnlockedWith(paths, privateKeyHashes());
}

void lockPrivate(const Paths &paths) {
    removeRegularFile(unlockFile(paths));
}
