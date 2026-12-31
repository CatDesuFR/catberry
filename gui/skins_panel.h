#pragma once

#include "app.h"
#include "../src/files.h"
#include "../src/skin_preview.h"

namespace skin {
constexpr size_t maxSkins = 12;

bool readTexture(const fs::path &file, Image &image, std::string &error);
bool readMesh(const fs::path &file, Mesh &mesh, std::string &error);

class Panel {
public:
    bool full() const { return entries.size() >= maxSkins; }
    void add(fs::path file, Image image);
    void setMesh(fs::path file, Mesh mesh);
    void draw(float scale, bool picking, void (*pick)(bool mesh), void (*copied)());
    void releaseTextures();

private:
    struct Entry { fs::path file; Image image; };

    void drawOrbit(float width, float height, float scale);
    void drawFlat(float width, float height);
    void select(size_t entry);

    const Mesh builtin = arcCaster();
    const Image sample = sampleSkin();
    std::vector<Entry> entries;
    size_t selected = 0; // 0 is the sample, subsequent indices are imported images.
    Mesh importedMesh;
    fs::path meshFile;
    Camera camera;
    bool useImportedMesh = false, shaded = true, flat = false, dirty = true;
    ImTextureID orbitTexture = 0, flatTexture = 0;
    int renderW = 0, renderH = 0;
    std::vector<uint8_t> pixels;
};
} // namespace skin
