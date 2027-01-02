// Downloads over HTTPS with curl (Windows 10 and 11 have it built in).
#pragma once

#include "files.h"

// What a long job tells the window, and how the window stops it. Used from two threads.
struct Report {
    std::function<void(const std::string &)> say = [](const std::string &) {};
    std::function<void(uint64_t done, uint64_t all)> progress = [](uint64_t, uint64_t) {};
    std::function<bool()> stopped = [] { return false; };
};

struct Remote {
    std::string url, sha256;
    uint64_t size = 0;
};

// Downloads to `file`. What an earlier try left is continued. The file only appears when
// its size and SHA-256 are right; otherwise it throws Fail.
void download(const Remote &what, const fs::path &file, const Report &report);
