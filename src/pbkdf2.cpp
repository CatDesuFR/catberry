#include "pbkdf2.h"

#include "sha256.h"

namespace {
const std::size_t kBlock = 64;  // SHA-256 block size
const std::size_t kHash = 32;   // SHA-256 output size
} // namespace

std::string hmacSha256(const std::string &key, const std::string &message) {
    std::string k = key.size() > kBlock ? sha256Raw(key) : key;
    k.resize(kBlock, '\0');
    std::string ipad(kBlock, 0), opad(kBlock, 0);
    for (std::size_t i = 0; i < kBlock; i++) {
        ipad[i] = static_cast<char>(k[i] ^ 0x36);
        opad[i] = static_cast<char>(k[i] ^ 0x5c);
    }
    return sha256Raw(opad + sha256Raw(ipad + message));
}

std::string pbkdf2Sha256(const std::string &password, const std::string &salt, std::uint32_t iterations, std::size_t dkLen) {
    std::string out;
    std::uint32_t blocks = static_cast<std::uint32_t>((dkLen + kHash - 1) / kHash);
    for (std::uint32_t i = 1; i <= blocks; i++) {
        std::string block = salt;
        block.push_back(static_cast<char>((i >> 24) & 0xff));
        block.push_back(static_cast<char>((i >> 16) & 0xff));
        block.push_back(static_cast<char>((i >> 8) & 0xff));
        block.push_back(static_cast<char>(i & 0xff));
        std::string u = hmacSha256(password, block);
        std::string t = u;
        for (std::uint32_t j = 1; j < iterations; j++) {
            u = hmacSha256(password, u);
            for (std::size_t k = 0; k < kHash; k++) t[k] = static_cast<char>(t[k] ^ u[k]);
        }
        out += t;
    }
    out.resize(dkLen);
    return out;
}
