// Downloads into a temporary folder, and checking them against SHA256SUMS.
#pragma once

#include <string>

// A new, empty folder that is removed, with everything in it, when this
// goes away.
class TempDir {
public:
    explicit TempDir(const std::string &parent = {});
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
// True when the file's SHA-256 is `expected` (any letter case).
bool sha256Matches(const std::string &file, const std::string &expected);

// An HTTP response for authenticated Roblox calls.
struct HttpResult {
    int status = 0;        // HTTP status (200, 403, ...); 0 for file:// or no connection
    std::string body;      // response body
    std::string csrfToken; // the x-csrf-token response header value, if any
};

// Runs curl for `method` ("GET"/"POST"/"PATCH") on `url`. A non-empty `cookie`
// is sent as a Cookie: header, `csrfToken` as x-csrf-token, `body` as a JSON
// request body. The cookie rides only in a header file, never in the URL or
// argv. Returns true when curl ran; read `out.status` for the HTTP result.
bool authedRequest(const std::string &method, const std::string &url,
                   const std::string &cookie, const std::string &csrfToken,
                   const std::string &body, HttpResult &out);

// Case-insensitive lookup of a header value in curl's raw -D dump (last
// occurrence wins); empty when the header is absent.
std::string parseResponseHeader(const std::string &headerDump, const std::string &name);
