#include "keys.h"

#include "accounts.h"
#include "ed25519.h"

#include <cctype>
#include <cstdlib>
#include <sstream>

namespace fs = std::filesystem;

namespace {
// The other half of ~/.config/catberry/key-signing-key on the developer's PC.
const char *const kPublicKey = "8baeba5fee2946e25b7b62a041e840396ad729b89f1bf17f69b397f93f19456c";

std::string unhex(const std::string &h) {
    std::string o;
    for (size_t i = 0; i + 1 < h.size(); i += 2) {
        if (!std::isxdigit((unsigned char)h[i]) || !std::isxdigit((unsigned char)h[i + 1])) return "";
        o.push_back(char(std::strtol(h.substr(i, 2).c_str(), nullptr, 16)));
    }
    return o;
}

std::string upper(std::string s) {
    for (char &c : s) c = char(std::toupper((unsigned char)c));
    return s;
}

std::string clean(const std::string &key) {
    std::string out;
    for (unsigned char c : key)
        if (!std::isspace(c)) out.push_back(char(c));
    return upper(out);
}

std::string message(const std::string &tool, const std::string &id) { return "catberry-key-1\n" + tool + "\n" + id; }

// The seed, if this PC has the one that belongs to kPublicKey.
bool signingSeed(std::string &seed) {
    std::string text;
    if (!readSmallFile(signingKeyFile(), text)) return false;
    while (!text.empty() && std::isspace((unsigned char)text.back())) text.pop_back();
    seed = unhex(text);
    return seed.size() == 32 && ed25519PublicKey(seed) == unhex(kPublicKey);
}
} // namespace

bool needsKey(const std::string &tool) { return tool == "chablis" || tool == "olive"; }

fs::path signingKeyFile() {
#ifdef _WIN32
    const char *base = std::getenv("APPDATA");
    return fs::path(base && *base ? base : ".") / "catberry" / "key-signing-key";
#else
    const char *base = std::getenv("XDG_CONFIG_HOME"), *home = std::getenv("HOME");
    return (base && *base ? fs::path(base) : fs::path(home && *home ? home : ".") / ".config") / "catberry" / "key-signing-key";
#endif
}

bool validId(const std::string &id) {
    size_t at = id.find('#');
    std::string raw;
    return at != std::string::npos && at > 0 && at <= 32 && id.size() == at + 9 && fromBase32(id.substr(at + 1), raw) &&
           id.find_first_of(" \t\r\n") == std::string::npos;
}

std::string makeKey(const std::string &seed, const std::string &tool, const std::string &id) {
    return upper(tool) + "-" + base32(ed25519Sign(seed, message(tool, id)));
}

std::string keyOpens(const std::string &publicKey, const std::string &key, const std::string &id) {
    const std::string k = clean(key);
    size_t dash = k.find('-');
    std::string signature;
    if (dash == std::string::npos || !fromBase32(k.substr(dash + 1), signature)) return "";
    for (const char *tool : {"chablis", "olive"})
        if (k.substr(0, dash) == upper(tool) && ed25519Verify(publicKey, message(tool, id), signature)) return tool;
    return "";
}

bool activateWith(const std::string &publicKey, const fs::path &dir, const std::string &key, std::string &tool, std::string &error) {
    const std::string user = currentUser(dir);
    if (user.empty()) {
        error = "Log in first: catberry login NAME (new here? catberry register NAME)";
        return false;
    }
    const std::string id = accountId(dir, user);
    tool = keyOpens(publicKey, key, id);
    if (tool.empty()) {
        error = "This key isn't for your account, or part of it is missing. Your account is " + id + ".";
        return false;
    }
    if (activatedWith(publicKey, dir, tool)) return true;
    std::string all;
    readSmallFile(dir / "keys", all);
    if (!all.empty() && all.back() != '\n') all += "\n";
    if (!writePrivateFile(dir / "keys", all + id + " " + clean(key) + "\n")) {
        error = "The key couldn't be saved in " + dir.string() + ".";
        return false;
    }
    return true;
}

bool activatedWith(const std::string &publicKey, const fs::path &dir, const std::string &tool) {
    const std::string user = currentUser(dir);
    std::string all;
    if (user.empty() || !readSmallFile(dir / "keys", all)) return false;
    const std::string id = accountId(dir, user);
    std::istringstream lines(all);
    for (std::string owner, key; lines >> owner >> key;)
        if (owner == id && keyOpens(publicKey, key, id) == tool) return true;
    return false;
}

bool createKey(const std::string &tool, const std::string &id, std::string &key, std::string &error) {
    std::string seed;
    if (!needsKey(tool)) error = tool + " needs no key. Keys are for chablis and olive.";
    else if (!developerName(currentUser(accountsDir()))) error = "Only the developer account can make keys. Log in first: catberry login CatDesu";
    else if (!signingSeed(seed)) error = "This PC doesn't have the signing key (" + signingKeyFile().string() + ").";
    else if (!validId(id)) error = "Give the account with its code, as `catberry whoami` shows it there, for example alex#7F3K9QWX";
    else {
        size_t at = id.find('#');
        key = makeKey(seed, tool, id.substr(0, at) + upper(id.substr(at)));
        return true;
    }
    return false;
}

bool activateKey(const std::string &key, std::string &tool, std::string &error) {
    return activateWith(unhex(kPublicKey), accountsDir(), key, tool, error);
}

bool mayUse(const std::string &tool, std::string &why) {
    if (!needsKey(tool)) return true;
    const std::string user = currentUser(accountsDir());
    if (user.empty()) {
        why = tool + " needs a login and a key. Log in with: catberry login NAME (new here? catberry register NAME)";
        return false;
    }
    std::string seed;
    if (developerName(user) && signingSeed(seed)) return true; // the developer's own PC
    if (activatedWith(unhex(kPublicKey), accountsDir(), tool)) return true;
    why = tool + " needs a key. Send CatDesu your account, " + accountId(accountsDir(), user) + ", then run: catberry activate KEY";
    return false;
}
