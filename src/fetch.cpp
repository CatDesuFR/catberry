#include "fetch.h"

#include "files.h"
#include "process.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

TempDir::TempDir(const std::string &parent) {
#ifdef _WIN32
    std::error_code ec;
    fs::path base = parent.empty() ? fs::temp_directory_path(ec) : fs::path(parent);
    for (int i = 0; i < 100 && path_.empty(); ++i) {
        fs::path p = base / ("catberry-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount()) +
                             "-" + std::to_string(i));
        if (fs::create_directory(p, ec)) path_ = p.string();
    }
#else
    const char *tmp = std::getenv("TMPDIR");
    std::string pattern = (parent.empty() ? std::string(tmp && *tmp ? tmp : "/tmp") : parent) + "/catberry-XXXXXX";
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

bool fetchUrl(const std::string &url, const std::string &file, int &status) {
#ifdef _WIN32
    const char *curl = "curl.exe";
#else
    const char *curl = "curl";
#endif
    // -s: no progress and no curl error lines; catberry says what went wrong.
    std::string out;
    bool ran = captureOutput({curl, "-sL", "--retry", "2", "-o", file, "-w", "%{http_code}", url}, out);
    status = std::atoi(out.c_str());
    return ran && (status == 0 || (status >= 200 && status < 300));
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

namespace {
std::string lower(std::string s) {
    for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trimmed(const std::string &s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
} // namespace

std::string parseResponseHeader(const std::string &dump, const std::string &name) {
    const std::string want = lower(name);
    std::string result; // last occurrence wins (final response after redirects)
    size_t pos = 0;
    while (pos < dump.size()) {
        const size_t eol = dump.find('\n', pos);
        const std::string line = dump.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
        pos = eol == std::string::npos ? dump.size() : eol + 1;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        if (lower(trimmed(line.substr(0, colon))) == want) result = trimmed(line.substr(colon + 1));
    }
    return result;
}

bool authedRequest(const std::string &method, const std::string &url, const std::string &cookie,
                   const std::string &csrfToken, const std::string &body, HttpResult &out) {
#ifdef _WIN32
    const char *curl = "curl.exe";
#else
    const char *curl = "curl";
#endif
    TempDir tmp;
    const std::string bodyFile = tmp.path() + "/body";
    const std::string hdrFile = tmp.path() + "/hdr";
    // --proto-redir =https keeps the cookie from following a redirect off HTTPS.
    std::vector<std::string> args = {curl, "-sL", "--proto-redir", "=https", "--retry", "2", "-X", method,
                                     "-o",   bodyFile, "-D", hdrFile, "-w", "%{http_code}"};
    // The cookie is a full-account secret: pass it from a file inside the 0700
    // TempDir (curl -H @file), never on the command line where other processes
    // could read it from argv.
    if (!cookie.empty()) {
        const std::string cookieHdr = tmp.path() + "/cookiehdr";
        if (writeFile(cookieHdr, "Cookie: " + cookie + "\n")) {
            args.push_back("-H");
            args.push_back("@" + cookieHdr);
        }
    }
    if (!csrfToken.empty()) {
        args.push_back("-H");
        args.push_back("x-csrf-token: " + csrfToken);
    }
    if (!body.empty()) {
        args.push_back("-H");
        args.push_back("Content-Type: application/json");
        args.push_back("--data-raw");
        args.push_back(body);
    }
    args.push_back(url);

    std::string statusOut;
    const bool ran = captureOutput(args, statusOut);
    out.status = std::atoi(statusOut.c_str());
    std::string hdr;
    readFile(hdrFile, hdr);
    readFile(bodyFile, out.body);
    out.csrfToken = parseResponseHeader(hdr, "x-csrf-token");
    return ran;
}
