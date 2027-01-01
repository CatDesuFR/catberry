// Downloads into a temporary folder, and checking them against SHA256SUMS.
#pragma once

#include <string>

// A new, empty folder that is removed, with everything in it, when this
// goes away.
class TempDir {
public:
    TempDir();
    ~TempDir();
    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
    const std::string &path() const { return path_; }

private:
    std::string path_;
};

// Downloads `url` to `file` with curl. `status` is the server's HTTP answer
// (200, 404, ...), or 0 when there was none (no connection, file:// URLs).
// True only for a complete download with a 2xx answer (or none, for file://).
bool fetchUrl(const std::string &url, const std::string &file, int &status);
// The same, when the reason does not matter.
bool download(const std::string &url, const std::string &file);
// The same with a loading bar: drawn in a terminal, or as progress lines for
// the window (CATBERRY_GUI=1). `what` is what it says, "Downloading ac 2.0.1".
bool downloadShown(const std::string &url, const std::string &file, const std::string &what);
// For the window: what is being done, and how far it is (-1: not known).
void showProgress(int percent, const std::string &what);
// The last Content-Length in the headers curl wrote, 0 if none (the last
// answer counts: GitHub's first one is only a redirect).
unsigned long long lengthFromHeaders(const std::string &headers);
// True when the file's SHA-256 is `expected` (any letter case).
bool sha256Matches(const std::string &file, const std::string &expected);
