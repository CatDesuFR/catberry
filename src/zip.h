// Reading single files out of a zip (Roblox's APK, the pack gallery).
#pragma once

#include "files.h"

#include <vector>

class Zip {
public:
    explicit Zip(const fs::path &file);
    bool ok() const { return ok_; }
    std::vector<std::string> names() const;
    bool read(const std::string &name, std::string &out, size_t limit = 64u << 20) const;

private:
    struct Entry { std::string name; uint32_t offset, packed, size; uint16_t method; };
    fs::path file_;
    std::vector<Entry> entries_;
    bool ok_ = false;
};
