#include "tests.h"
#include "../src/texture_library.h"

#include <algorithm>

void testTextureLibrary() {
    TempDir tmp;
    const auto root = fs::path(tmp.path()) / "local-textures";
    const auto png = root / "A texture.PNG";
    const auto jpeg = root / "B texture.jpeg";
    const auto invalid = root / "C broken.jpg";
    const std::string pngBytes = slurp("tests/data/dot.png");
    CHECK(writeFile(png, pngBytes));
    CHECK(writeFile(jpeg, slurp("assets/studio/concrete_floor_02.jpg")));
    CHECK(writeFile(invalid, "Not an image"));
    CHECK(writeFile(root / "subfolder" / "hidden.png", pngBytes));
    CHECK(writeFile(root / "ignore.txt", pngBytes));
    fs::create_symlink(png, root / "link.png");

    std::string error;
    CHECK(textures::bundledFiles(root, error) == (std::vector<fs::path>{png, jpeg, invalid}));
    CHECK(error.empty());
    const auto linkedFolder = root.parent_path() / "linked-folder";
    fs::create_directory_symlink(root, linkedFolder);
    CHECK(textures::bundledFiles(linkedFolder, error).empty() && !error.empty());
    CHECK(textures::bundledFiles(root.parent_path() / "missing", error).empty() && error.empty());

    Image image;
    CHECK(textures::readPicture(png, image, error, true, true));
    CHECK(image.w == 16 && image.h == 16);
    CHECK(textures::readPicture(jpeg, image, error, true) && image.w > 0 && image.h > 0 && image.alpha.empty());
    CHECK(!textures::readPicture(invalid, image, error, true, true) && !error.empty());
    CHECK(!textures::readPicture(root / "link.png", image, error, true, true));
    CHECK(!textures::readPicture(linkedFolder / png.filename(), image, error, true, true));

    const Image transparentEdge{4, 2,
        {0, 0, 0, 0, 0, 0, 255, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0, 0, 255, 0, 0},
        {0, 0, 255, 255, 0, 0, 255, 255}};
    const auto softer = textures::downsample(transparentEdge, 2);
    CHECK(softer.w == 2 && softer.h == 1);
    CHECK(softer.rgb == (std::vector<uint8_t>{0, 0, 0, 255, 0, 0}));
    CHECK(softer.alpha == (std::vector<uint8_t>{0, 255}));
    const auto blended = textures::downsample(transparentEdge, 1);
    CHECK(blended.rgb == (std::vector<uint8_t>{255, 0, 0}));
    CHECK(blended.alpha == (std::vector<uint8_t>{128}));

    for (size_t i = 0; i < textures::maxEntries; ++i)
        CHECK(writeFile(root / ("example-" + std::to_string(i) + ".png"), pngBytes));
    const auto limited = textures::bundledFiles(root, error);
    CHECK(limited.size() == textures::maxEntries && std::is_sorted(limited.begin(), limited.end()) && !error.empty());
}
