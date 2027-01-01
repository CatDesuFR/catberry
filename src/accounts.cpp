#include "accounts.h"

#include "pbkdf2.h"
#include "sha256.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
extern "C" BOOLEAN NTAPI SystemFunction036(PVOID, ULONG); // RtlGenRandom
#endif

namespace fs = std::filesystem;

namespace {
const std::uint32_t kIterations = 200000;
const char *const kAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

std::string toHex(const std::string &s) {
    static const char *h = "0123456789abcdef";
    std::string o;
    for (unsigned char c : s) {
        o.push_back(h[c >> 4]);
        o.push_back(h[c & 15]);
    }
    return o;
}

std::string fromHex(const std::string &h) {
    std::string o;
    for (size_t i = 0; i + 1 < h.size(); i += 2) o.push_back(char(std::strtol(h.substr(i, 2).c_str(), nullptr, 16)));
    return o;
}

// One clean word: the file's fields are split at ':'.
bool validName(const std::string &u) {
    if (u.empty() || u.size() > 32) return false;
    for (unsigned char c : u)
        if (!((c < 128 && std::isalnum(c)) || c == '.' || c == '_' || c == '-')) return false;
    return u != "." && u != "..";
}

bool randomBytes(std::string &out) {
#ifdef _WIN32
    return SystemFunction036(&out[0], ULONG(out.size()));
#else
    std::ifstream in("/dev/urandom", std::ios::binary);
    return bool(in.read(&out[0], std::streamsize(out.size())));
#endif
}

struct Record {
    std::string user, salt, hash;
    std::uint32_t rounds = 0;
};

bool find(const fs::path &dir, const std::string &user, Record &out) {
    std::string data;
    if (!readSmallFile(dir / "accounts", data)) return false;
    std::istringstream in(data);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string rounds, salt, hash;
        if (!std::getline(fields, out.user, ':') || !std::getline(fields, rounds, ':') || !std::getline(fields, salt, ':') ||
            !std::getline(fields, hash) || out.user != user)
            continue;
        out.rounds = std::uint32_t(std::strtoul(rounds.c_str(), nullptr, 10));
        out.salt = fromHex(salt);
        out.hash = fromHex(hash);
        return out.rounds > 0 && !out.salt.empty() && out.hash.size() == 32;
    }
    return false;
}

bool sameText(const std::string &a, const std::string &b) {
    unsigned char d = a.size() != b.size();
    for (size_t i = 0; i < a.size() && i < b.size(); i++) d = (unsigned char)(d | (a[i] ^ b[i]));
    return d == 0;
}
} // namespace

fs::path accountsDir() {
    const char *test = std::getenv("CATBERRY_ACCOUNTS");
    if (test && *test) return test;
#ifdef _WIN32
    const char *local = std::getenv("LOCALAPPDATA");
    return fs::path(local && *local ? local : ".") / "catberry" / "account";
#else
    const char *home = std::getenv("HOME");
    return fs::path(home && *home ? home : ".") / ".local/share/catberry/chablis";
#endif
}

bool readSmallFile(const fs::path &file, std::string &content) {
    std::error_code ec;
    if (!fs::is_regular_file(file, ec) || fs::file_size(file, ec) > (4u << 20) || ec) return false;
    std::ifstream in(file, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    if (!in) return false;
    content = s.str();
    return true;
}

bool writePrivateFile(const fs::path &file, const std::string &content) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    fs::path tmp = file;
    tmp += ".catberry-tmp";
    fs::remove(tmp, ec);
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        fs::permissions(tmp, fs::perms::owner_read | fs::perms::owner_write, ec);
        out << content;
        out.flush();
        if (!out) {
            out.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, file, ec);
    if (!ec) return true;
    fs::remove(tmp, ec);
    return false;
}

std::string base32(const std::string &bytes) {
    std::string out;
    unsigned buffer = 0;
    int bits = 0;
    for (unsigned char c : bytes) {
        buffer = (buffer << 8) | c;
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            out.push_back(kAlphabet[(buffer >> bits) & 31]);
        }
        buffer &= (1u << bits) - 1;
    }
    if (bits) out.push_back(kAlphabet[(buffer << (5 - bits)) & 31]);
    return out;
}

bool fromBase32(const std::string &text, std::string &bytes) {
    std::string out;
    unsigned buffer = 0;
    int bits = 0;
    for (char c : text) {
        char u = char(std::toupper((unsigned char)c));
        if (u == 'O') u = '0';
        if (u == 'I' || u == 'L') u = '1';
        const std::string all = kAlphabet;
        size_t at = all.find(u);
        if (at == std::string::npos) return false;
        buffer = (buffer << 5) | unsigned(at);
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(char((buffer >> bits) & 255));
        }
        buffer &= (1u << bits) - 1;
    }
    if (buffer) return false;
    bytes = out;
    return true;
}

bool registerAccount(const fs::path &dir, const std::string &user, const std::string &password, std::string &error) {
    if (!validName(user)) {
        error = "A username can have only letters, digits, dot, dash and underscore (up to 32).";
        return false;
    }
    if (password.empty()) {
        error = "The password can't be empty.";
        return false;
    }
    std::string existing, salt(16, '\0');
    std::error_code ec;
    if (fs::exists(dir / "accounts", ec) && !readSmallFile(dir / "accounts", existing)) {
        error = "The accounts file can't be read: " + (dir / "accounts").string();
        return false;
    }
    std::istringstream lines(existing);
    for (std::string line; std::getline(lines, line);)
        if (line.substr(0, line.find(':')) == user) {
            error = "That username is taken on this PC.";
            return false;
        }
    if (!randomBytes(salt)) {
        error = "This PC gave no random numbers; no account was made.";
        return false;
    }
    if (!existing.empty() && existing.back() != '\n') existing += "\n";
    const std::string hash = pbkdf2Sha256(password, salt, kIterations, 32);
    if (!writePrivateFile(dir / "accounts",
                          existing + user + ":" + std::to_string(kIterations) + ":" + toHex(salt) + ":" + toHex(hash) + "\n")) {
        error = "The account couldn't be saved in " + dir.string() + ".";
        return false;
    }
    return true;
}

bool loginAccount(const fs::path &dir, const std::string &user, const std::string &password, std::string &error) {
    Record r;
    if (!find(dir, user, r) || !sameText(pbkdf2Sha256(password, r.salt, r.rounds, 32), r.hash)) {
        error = "Wrong username or password.";
        return false;
    }
    if (!writePrivateFile(dir / "session", user)) {
        error = "The login couldn't be saved in " + dir.string() + ".";
        return false;
    }
    return true;
}

void logoutAccount(const fs::path &dir) {
    std::error_code ec;
    fs::remove(dir / "session", ec);
}

std::string currentUser(const fs::path &dir) {
    std::string user;
    if (!readSmallFile(dir / "session", user)) return "";
    while (!user.empty() && (user.back() == '\n' || user.back() == '\r')) user.pop_back();
    Record r;
    return find(dir, user, r) ? user : "";
}

std::string accountId(const fs::path &dir, const std::string &user) {
    Record r;
    if (!find(dir, user, r)) return "";
    return user + "#" + base32(sha256Raw("catberry-account-1\n" + user + "\n" + r.salt).substr(0, 5));
}

bool developerName(const std::string &user) {
    std::string low;
    for (unsigned char c : user) low.push_back(char(std::tolower(c)));
    return low == "catdesu";
}
