// Roblox's sky files: KTX 1 textures with ETC1 colours and mipmaps.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;  // w * h * 3
    std::vector<uint8_t> alpha = {};  // empty for an opaque image
};

struct SkyFormat {
    int size = 0, mips = 0;
    uint32_t glFormat = 0;
    std::string header;  // the original's first bytes, reused as they are
};

constexpr uint32_t kEtc1 = 0x8D64;

// False if the bytes aren't a KTX file Chablis can write.
bool readFormat(const std::string &ktx, SkyFormat &out);
// `image` must be format.size square.
std::string encodeKtx(const Image &image, const SkyFormat &format);
// The largest mip, for checks and previews.
bool decodeKtx(const std::string &ktx, Image &out);

// False if it isn't a picture, or has a side longer than `most`.
bool loadImage(const std::string &bytes, Image &out, int most = 8192, bool keepAlpha = false);
Image resize(const Image &in, int w, int h);
