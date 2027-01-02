#include "files.h"
#include "sha256.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef _WIN32
static std::wstring wide(const char *s) { return std::wstring(s, s + std::strlen(s)); }
fs::path env(const char *name) {
    const wchar_t *v = _wgetenv(wide(name).c_str());
    return v ? fs::path(v) : fs::path();
}
void setEnv(const char *name, const std::string &value) {
    _wputenv_s(wide(name).c_str(), path8(value).c_str());
}
#else
fs::path env(const char *name) {
    const char *v = std::getenv(name);
    return v ? fs::path(v) : fs::path();
}
void setEnv(const char *name, const std::string &value) { setenv(name, value.c_str(), 1); }
#endif
std::string envText(const char *name) { return text(env(name)); }

bool readFile(const fs::path &file, std::string &out, uint64_t limit) {
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return false;
    uint64_t size = fs::file_size(file, ec);
    if (ec || size > limit) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    out.assign(size_t(size), '\0');
    in.read(out.data(), std::streamsize(size));
    out.resize(size_t(in.gcount()));
    return !in.bad();
}

std::string readOrEmpty(const fs::path &file, uint64_t limit) {
    std::string out;
    if (!readFile(file, out, limit)) out.clear();
    return out;
}

fs::path hiddenName(const fs::path &dir, const std::string &what) {
    static std::atomic<unsigned> n{0};
#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#else
    long pid = long(getpid());
#endif
    return dir / ("." + what + "-" + std::to_string(pid) + "-" + std::to_string(n++));
}

void writeWhole(const fs::path &file, const std::string &data) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    // Through a link the real file is changed, so that the link stays.
    fs::path real = fs::is_symlink(file, ec) ? fs::weakly_canonical(file, ec) : file;
    if (ec || real.empty()) real = file;
    const fs::path temp = hiddenName(real.parent_path(), text(real.filename()) + ".tmp");
    bool ok = false;
#ifdef _WIN32
    HANDLE h = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        ok = true;
        for (size_t at = 0; ok && at < data.size();) {
            DWORD n = 0;
            ok = WriteFile(h, data.data() + at, DWORD(std::min<size_t>(data.size() - at, 1u << 30)), &n, nullptr) && n;
            at += n;
        }
        ok = ok && FlushFileBuffers(h);
        CloseHandle(h);
    }
#else
    struct stat had {};
    const mode_t mode = stat(real.c_str(), &had) == 0 ? had.st_mode & 0777 : 0644;
    int fd = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    if (fd >= 0) {
        ok = true;
        for (size_t at = 0; ok && at < data.size();) {
            ssize_t n = write(fd, data.data() + at, data.size() - at);
            ok = n > 0;
            at += n > 0 ? size_t(n) : 0;
        }
        ok = ok && fsync(fd) == 0;
        ok = close(fd) == 0 && ok;
    }
#endif
    if (ok) {
        try {
            replaceFile(temp, real);
            return;
        } catch (...) {
            fs::remove(temp, ec);
            throw;
        }
    }
    fs::remove(temp, ec);
    throw Fail("Could not write " + text(file) + ". Is the disk full, or the folder read-only?");
}

void moved(const fs::path &from, const fs::path &to, std::error_code &ec) {
    fs::rename(from, to, ec);
#ifdef _WIN32
    for (int i = 0; ec && i < 10; i++) { Sleep(50); fs::rename(from, to, ec); }
#endif
}
std::string cut(const std::string &s, size_t bytes) {
    if (s.size() <= bytes) return s;
    while (bytes && ((unsigned char)s[bytes] & 0xC0) == 0x80) bytes--;
    return s.substr(0, bytes);
}
void replaceFile(const fs::path &from, const fs::path &to) {
    std::error_code ec;
    moved(from, to, ec);
    if (ec) throw Fail("Could not replace " + text(to) + ": " + ec.message() + ".");
}

std::string sha256File(const fs::path &file, const std::function<bool()> &stopped) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return "";
    Sha256 sum;
    std::vector<char> part(1 << 20);
    while (in) {
        if (stopped && stopped()) return "";
        in.read(part.data(), std::streamsize(part.size()));
        sum.add(part.data(), size_t(in.gcount()));
    }
    return in.bad() ? "" : sum.hex();
}

uint64_t freeSpace(const fs::path &dir) {
    std::error_code ec;
    fs::path at = dir;
    while (!at.empty() && !fs::exists(at, ec) && at != at.parent_path()) at = at.parent_path();
    auto s = fs::space(at.empty() ? fs::path(".") : at, ec);
    return ec ? UINT64_MAX : uint64_t(s.available);
}

static void walk(const fs::path &dir, const std::string &prefix, int depth, std::vector<std::string> &out) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        auto kind = it->symlink_status(e);
        std::string name = text(it->path().filename());
        if (fs::is_directory(kind) && depth < 32) walk(it->path(), prefix + name + "/", depth + 1, out);
        else if (fs::is_regular_file(kind)) out.push_back(prefix + name);
    }
}
std::vector<std::string> filesIn(const fs::path &dir) {
    std::vector<std::string> out;
    walk(dir, "", 0, out);
    std::sort(out.begin(), out.end());
    return out;
}

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::string lower(std::string s) {
    for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return s;
}
bool startsWith(const std::string &s, const std::string &with) { return s.compare(0, with.size(), with) == 0; }
bool endsWith(const std::string &s, const std::string &with) {
    return s.size() >= with.size() && s.compare(s.size() - with.size(), with.size(), with) == 0;
}
std::vector<std::string> split(const std::string &s, char at) {
    std::vector<std::string> out;
    size_t from = 0;
    for (size_t i; (i = s.find(at, from)) != std::string::npos; from = i + 1) out.push_back(s.substr(from, i - from));
    out.push_back(s.substr(from));
    return out;
}
std::string sizeText(uint64_t n) {
    char b[32];
    if (n < 1000) std::snprintf(b, sizeof b, "%d B", int(n));
    else if (n < 1000000) std::snprintf(b, sizeof b, "%.0f kB", double(n) / 1e3);
    else if (n < 1000000000) std::snprintf(b, sizeof b, "%.0f MB", double(n) / 1e6);
    else std::snprintf(b, sizeof b, "%.1f GB", double(n) / 1e9);
    return b;
}
std::string timeText(const fs::path &file) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA d;
    SYSTEMTIME utc, t;
    if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &d) || !FileTimeToSystemTime(&d.ftLastWriteTime, &utc) ||
        !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &t)) return "";
    char b[40];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return b;
#else
    struct stat st {};
    if (stat(file.c_str(), &st) != 0) return "";
    struct tm t {};
    localtime_r(&st.st_mtime, &t);
    char b[40];
    std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", &t);
    return b;
#endif
}
std::string stamp() {
    std::time_t now = std::time(nullptr);
    struct tm t {};
#ifdef _WIN32
    gmtime_s(&t, &now);
#else
    gmtime_r(&now, &t);
#endif
    char b[40];
    std::strftime(b, sizeof b, "%Y%m%d-%H%M%S", &t);
    return b;
}
bool isUtf8(const std::string &s) {
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        int n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
        if (n < 0 || i + size_t(n) >= s.size() + (n ? 0 : 1)) return false;
        for (int k = 1; k <= n; k++) if (((unsigned char)s[i + size_t(k)] & 0xC0) != 0x80) return false;
        unsigned char d = n ? (unsigned char)s[i + 1] : 0;
        if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F)) return false;
        i += size_t(n) + 1;
    }
    return true;
}
