// Reading and writing zip files. Everything read is checked: sizes, CRC-32, and no entry
// past the end of the file. Written ones are stored, not packed.
#pragma once

#include "files.h"

#include <fstream>

uint32_t crc32(const void *data, size_t n, uint32_t before = 0);

class Zip {
public:
    struct Entry { std::string name; uint64_t offset, packed, size; uint32_t crc; uint16_t method; bool link; };
    explicit Zip(const fs::path &file);
    bool ok() const { return ok_; }
    const std::vector<Entry> &entries() const { return entries_; }
    const Entry *find(const std::string &name) const;
    bool read(const Entry &entry, std::string &out, uint64_t limit = 512u << 20) const;
    bool read(const std::string &name, std::string &out, uint64_t limit = 512u << 20) const;

private:
    fs::path file_;
    std::vector<Entry> entries_;
    bool ok_ = false;
};

// Throws Fail when something cannot be written. finish() puts the file in its place.
class ZipOut {
public:
    explicit ZipOut(const fs::path &file);
    ~ZipOut();
    void add(const std::string &name, const std::string &data);
    void addFolder(const std::string &name);
    void finish();

private:
    void put(const std::string &data);
    fs::path file_, temp_;
    std::ofstream out_;
    std::string directory_;
    uint64_t at_ = 0;
    uint16_t count_ = 0;
    bool done_ = false;
};
