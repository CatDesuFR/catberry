#include "accounts.h"

#include "files.h"
#include "pbkdf2.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

namespace {
const std::uint32_t kIterations = 200000;  // PBKDF2 rounds for a new account
const std::size_t kSaltLen = 16;
const std::size_t kHashLen = 32;

fs::path accountsFile(const Paths &p) { return p.data / "accounts"; }
fs::path sessionFile(const Paths &p) { return p.data / "session"; }

std::string toHex(const std::string &s) {
    static const char *h = "0123456789abcdef";
    std::string o;
    o.reserve(s.size() * 2);
    for (unsigned char c : s) {
        o.push_back(h[c >> 4]);
        o.push_back(h[c & 0xf]);
    }
    return o;
}

std::string fromHex(const std::string &h) {
    auto v = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    std::string o;
    o.reserve(h.size() / 2);
    for (std::size_t i = 0; i + 1 < h.size(); i += 2) o.push_back(static_cast<char>((v(h[i]) << 4) | v(h[i + 1])));
    return o;
}

// Letters, digits, dot, dash or underscore, 1..32 chars. No ':' (the field
// separator) and no whitespace, so a username is always one clean token.
bool validUsername(const std::string &u) {
    if (u.empty() || u.size() > 32) return false;
    for (unsigned char c : u)
        if (!(std::isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
    return true;
}

std::string randomBytes(std::size_t n) {
    std::string b(n, '\0');
    std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (urandom && urandom.read(&b[0], static_cast<std::streamsize>(n))) return b;
    for (char &c : b) c = static_cast<char>(std::rand() & 0xff);
    return b;
}

struct Record {
    std::string user;
    std::uint32_t iters = 0;
    std::string salt;
    std::string hash;
};

std::vector<Record> load(const Paths &p) {
    std::vector<Record> out;
    std::string data;
    if (!readFile(accountsFile(p), data)) return out;
    std::istringstream in(data);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream ls(line);
        std::string user, iters, salt, hash;
        if (std::getline(ls, user, ':') && std::getline(ls, iters, ':') && std::getline(ls, salt, ':') && std::getline(ls, hash)) {
            Record r;
            r.user = user;
            r.iters = static_cast<std::uint32_t>(std::strtoul(iters.c_str(), nullptr, 10));
            r.salt = fromHex(salt);
            r.hash = fromHex(hash);
            out.push_back(r);
        }
    }
    return out;
}

// Length-independent of a mismatch so a wrong password can't be timed out.
bool constantTimeEqual(const std::string &a, const std::string &b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); i++) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}
} // namespace

bool registerAccount(const Paths &paths, const std::string &username, const std::string &password, std::string &error) {
    if (!validUsername(username)) {
        error = "A username can use only letters, digits, dot, dash or underscore (up to 32).";
        return false;
    }
    if (password.empty()) {
        error = "The password can't be empty.";
        return false;
    }
    for (const auto &r : load(paths))
        if (r.user == username) {
            error = "That username is taken.";
            return false;
        }
    std::string salt = randomBytes(kSaltLen);
    std::string hash = pbkdf2Sha256(password, salt, kIterations, kHashLen);
    std::string line = username + ":" + std::to_string(kIterations) + ":" + toHex(salt) + ":" + toHex(hash) + "\n";

    std::string existing;
    readFile(accountsFile(paths), existing);
    std::error_code ec;
    fs::create_directories(paths.data, ec);
    if (!writeFile(accountsFile(paths), existing + line)) {
        error = "Couldn't save the account to " + paths.data.string() + ".";
        return false;
    }
    return true;
}

bool verifyAccount(const Paths &paths, const std::string &username, const std::string &password) {
    for (const auto &r : load(paths))
        if (r.user == username) {
            std::string hash = pbkdf2Sha256(password, r.salt, r.iters, r.hash.size());
            return constantTimeEqual(hash, r.hash);
        }
    return false;
}

bool loginAccount(const Paths &paths, const std::string &username, const std::string &password, std::string &error) {
    if (!verifyAccount(paths, username, password)) {
        error = "Wrong username or password.";
        return false;
    }
    std::error_code ec;
    fs::create_directories(paths.data, ec);
    if (!writeFile(sessionFile(paths), username)) {
        error = "Couldn't save the session to " + paths.data.string() + ".";
        return false;
    }
    return true;
}

std::string currentUser(const Paths &paths) {
    std::string user;
    if (!readFile(sessionFile(paths), user)) return "";
    while (!user.empty() && (user.back() == '\n' || user.back() == '\r')) user.pop_back();
    return user;
}

void logout(const Paths &paths) { removeRegularFile(sessionFile(paths)); }
