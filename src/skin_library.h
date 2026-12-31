#pragma once

#include "paths.h"
#include "skin_preview.h"

namespace skin {
constexpr size_t maxPreviews = 32;

struct Preview {
    std::string name;
    fs::path model, texture; // An empty texture selects the neutral material.
    bool bundled = false;
};

bool readTexture(const fs::path &file, Image &image, std::string &error);
bool readMesh(const fs::path &file, Mesh &mesh, std::string &error);
bool loadPreview(const Preview &entry, Mesh &mesh, Image &image, std::string &error);
bool readPreviews(const Paths &paths, std::vector<Preview> &entries, std::string &error);
bool addPreview(const Paths &paths, const Preview &entry, std::vector<Preview> &entries, std::string &error);
bool removePreview(const Paths &paths, const std::string &name, std::vector<Preview> &entries, std::string &error);
bool readPreviewBundle(const fs::path &root, bool required, std::vector<Preview> &entries, std::string &error);
} // namespace skin
