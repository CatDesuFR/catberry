// SHA-256, as lowercase hex.
#pragma once

#include <cstdint>
#include <string>

// Adds up data that comes in pieces.
class Sha256 {
public:
    void add(const void *data, size_t n);
    std::string raw();  // ends it
    std::string hex();

private:
    uint32_t h_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char left_[64];
    size_t have_ = 0;
    uint64_t size_ = 0;
};

std::string sha256Hex(const std::string &data);
