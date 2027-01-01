#include "fetch.h"

#include "process.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

TempDir::TempDir() {
#ifdef _WIN32
    std::error_code ec;
    fs::path base = fs::temp_directory_path(ec);
    for (int i = 0; i < 100 && path_.empty(); ++i) {
        fs::path p = base / ("catberry-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount()) +
                             "-" + std::to_string(i));
        if (fs::create_directory(p, ec)) path_ = p.string();
    }
#else
    const char *tmp = std::getenv("TMPDIR");
    std::string pattern = std::string(tmp && *tmp ? tmp : "/tmp") + "/catberry-XXXXXX";
    std::vector<char> buf(pattern.begin(), pattern.end());
    buf.push_back('\0');
    if (mkdtemp(buf.data())) path_ = buf.data();
#endif
}

TempDir::~TempDir() {
    if (path_.empty()) return;
    std::error_code ec;
    fs::remove_all(path_, ec);
}

namespace {
bool fetchWith(const std::string &url, const std::string &file, const std::string &headers, int &status) {
#ifdef _WIN32
    const char *curl = "curl.exe";
#else
    const char *curl = "curl";
#endif
    // -s: no progress and no curl error lines; catberry says what went wrong.
    std::string out;
    std::vector<std::string> argv{curl, "-sL", "--retry", "2", "-o", file, "-w", "%{http_code}"};
    if (!headers.empty()) argv.insert(argv.end(), {"-D", headers});
    argv.push_back(url);
    bool ran = captureOutput(argv, out);
    status = std::atoi(out.c_str());
    return ran && (status == 0 || (status >= 200 && status < 300));
}

bool inWindow() {
    const char *gui = std::getenv("CATBERRY_GUI");
    return gui && std::string(gui) == "1";
}

bool inTerminal() {
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}
} // namespace

bool fetchUrl(const std::string &url, const std::string &file, int &status) { return fetchWith(url, file, "", status); }

void showProgress(int percent, const std::string &what) {
    if (!inWindow()) return;
    std::printf("@catberry-progress %d %s\n", percent, what.c_str());
    std::fflush(stdout);
}

unsigned long long lengthFromHeaders(const std::string &headers) {
    std::istringstream in(headers);
    unsigned long long length = 0;
    for (std::string line; std::getline(in, line);) {
        for (char &c : line) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (line.rfind("http/", 0) == 0) length = 0;
        if (line.rfind("content-length:", 0) == 0) length = std::strtoull(line.c_str() + 15, nullptr, 10);
    }
    return length;
}

bool downloadShown(const std::string &url, const std::string &file, const std::string &what) {
    const bool window = inWindow(), terminal = !window && inTerminal();
    const std::string headers = file + ".headers";
    std::atomic<bool> done{false};
    auto draw = [&](int percent) {
        if (window) showProgress(percent, what);
        if (terminal) {
            const int width = 30, full = percent < 0 ? 0 : percent * width / 100;
            std::printf("\r%s [%s%s] %3d%%", what.c_str(), std::string(size_t(full), '#').c_str(),
                        std::string(size_t(width - full), '.').c_str(), percent < 0 ? 0 : percent);
            std::fflush(stdout);
        }
    };
    std::thread watcher;
    if (window || terminal)
        watcher = std::thread([&] {
            int last = -2;
            while (!done) {
                std::ifstream in(headers, std::ios::binary);
                std::stringstream text;
                text << in.rdbuf();
                const unsigned long long total = lengthFromHeaders(text.str());
                std::error_code ec;
                const auto have = fs::file_size(file, ec);
                const int percent = ec || !total ? -1 : int(std::min<unsigned long long>(have * 100 / total, 99));
                if (percent != last) draw(last = percent);
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        });
    int status;
    const bool ok = fetchWith(url, file, headers, status);
    done = true;
    if (watcher.joinable()) watcher.join();
    if (ok) draw(100);
    if (terminal) std::printf("\n");
    std::error_code ec;
    fs::remove(headers, ec);
    return ok;
}

bool download(const std::string &url, const std::string &file) {
    int status;
    return fetchUrl(url, file, status);
}

namespace {
std::string lowerHex(const std::string &s) {
    std::string out;
    for (char c : s)
        if (std::isxdigit(static_cast<unsigned char>(c))) out += char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
} // namespace

bool sha256Matches(const std::string &file, const std::string &expected) {
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return false;
    std::string out;
#ifdef _WIN32
    // certutil prints a header line, the hash (older versions with spaces), and a footer.
    if (!captureOutput({"certutil", "-hashfile", file, "SHA256"}, out)) return false;
    size_t first = out.find('\n');
    if (first == std::string::npos) return false;
    size_t second = out.find('\n', first + 1);
    std::string hash = lowerHex(out.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1));
#else
    if (!captureOutput({"sha256sum", "--", file}, out)) return false;
    std::string hash = lowerHex(out.substr(0, out.find(' ')));
#endif
    return hash.size() == 64 && hash == lowerHex(expected);
}
