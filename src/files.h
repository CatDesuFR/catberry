// Files and names, the same on Linux and Windows. Text is UTF-8 everywhere.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// Something that cannot be done, in words for the player.
struct Fail : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline std::string text(const fs::path &p) { return p.u8string(); }
inline fs::path path8(const std::string &s) { return fs::u8path(s); }

fs::path env(const char *name);          // empty when it is not set
std::string envText(const char *name);
void setEnv(const char *name, const std::string &value);

bool readFile(const fs::path &file, std::string &out, uint64_t limit = 256u << 20);
std::string readOrEmpty(const fs::path &file, uint64_t limit = 256u << 20);
// Written next to `file` and renamed: a reader sees the old or the new file, whole.
void writeWhole(const fs::path &file, const std::string &data);
// Moves over a file that is there; says so when it is in use.
void replaceFile(const fs::path &from, const fs::path &to);
// fs::rename, which a virus scanner may hold up for a moment on Windows.
void moved(const fs::path &from, const fs::path &to, std::error_code &ec);
std::string sha256File(const fs::path &file, const std::function<bool()> &stopped = {});
uint64_t freeSpace(const fs::path &dir);

// The files under `dir`, relative, with '/', sorted. Links are left out.
std::vector<std::string> filesIn(const fs::path &dir);
// A name nobody else uses, beside others in `dir`.
fs::path hiddenName(const fs::path &dir, const std::string &what);

std::string trim(const std::string &s);
std::string lower(std::string s);
bool startsWith(const std::string &s, const std::string &with);
bool endsWith(const std::string &s, const std::string &with);
std::vector<std::string> split(const std::string &s, char at);
std::string sizeText(uint64_t bytes);
// "2027-01-02 14:05" of a file.
std::string timeText(const fs::path &file);
std::string stamp();  // 20270102-140503, now, UTC
// Valid UTF-8 or not; what comes from outside is checked before it is drawn or kept.
bool isUtf8(const std::string &s);
std::string cut(const std::string &s, size_t bytes);  // no letter in half
