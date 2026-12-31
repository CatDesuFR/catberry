#pragma once

#include "app.h"
#include "../src/skin_library.h"

namespace skin {
constexpr size_t maxSkins = 12;

class Panel {
public:
    bool full() const { return entries.size() >= maxSkins; }
    void loadLibrary(const Paths &paths, const fs::path &root, bool required);
    void add(fs::path file, Image image);
    void setMesh(fs::path file, Mesh mesh);
    void draw(float scale, bool picking, void (*pick)(bool mesh), void (*copied)());
    void releaseTextures();

private:
    struct Entry { fs::path file; Image image; };

    void drawOrbit(const Mesh &mesh, const Image &image, float width, float height, float scale);
    void drawFlat(const Image &image, float width, float height);
    void drawPreviewList();
    void drawSavePreview();
    void openPreview(const Preview &entry);
    void select(size_t entry);

    const Mesh builtin = arcCaster();
    const Image sample = sampleSkin();
    std::vector<Entry> entries;
    size_t selected = 0; // 0 is the sample, subsequent indices are imported images.
    Mesh importedMesh;
    fs::path meshFile;
    Paths paths;
    std::vector<Preview> saved, bundled;
    Preview opened;
    Mesh pairedMesh;
    Image pairedImage;
    std::string libraryError, bundleError, previewError, saveError;
    char previewName[81]{};
    bool neutral = false, previewLoaded = false;
    Camera camera;
    bool useImportedMesh = false, shaded = true, flat = false, dirty = true;
    ImTextureID orbitTexture = 0, flatTexture = 0;
    int renderW = 0, renderH = 0;
    std::vector<uint8_t> pixels;
};
} // namespace skin
