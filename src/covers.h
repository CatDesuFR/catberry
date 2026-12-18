#pragma once
// Answers the page's requests for https://xpui.app.spotify.com/spotifyao/covers/<name>.
#include <string>
#include <utility>
#include <vector>

struct CoverResponse {
    int status;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
};

// At most this much per answer, so long videos stream in pieces.
constexpr size_t kMaxCoverChunk = 2 * 1024 * 1024;

CoverResponse coverResponse(const std::string &coversDir, const std::string &url, const std::string &rangeHeader);
