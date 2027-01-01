#pragma once

#include "files.h"
#include "ktx.h"

#include <cstddef>

namespace textures {
constexpr size_t maxEntries = 32;

// Lists only direct PNG/JPEG files from the folder next to the executable.
std::vector<fs::path> bundledFiles(const fs::path &folder, std::string &error);
bool readPicture(const fs::path &file, Image &image, std::string &error,
                 bool keepAlpha = false, bool bundled = false);
Image downsample(const Image &image, int longestSide);
} // namespace textures
