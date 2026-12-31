#include "tests.h"
#include "../src/skin_preview.h"
#include "../src/skin_library.h"

#include <algorithm>
#include <cmath>

void testSkinPreview() {
    const std::string square =
        "mtllib ../../unopened.mtl\r\n"
        "v -1 -1 0\nv 1 -1 0\nv 1 1 0\nv -1 1 0\n"
        "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\n"
        "usemtl Ignored\n";
    skin::Mesh mesh;
    std::string error;
    CHECK(skin::parseObj(square + "f -4/-4/1 -3/-3/1 -2/-2/1 -1/-1/1 # quad", mesh, error));
    CHECK(mesh.size() == 2 && error.empty());
    for (const auto &triangle : mesh) for (const auto &corner : triangle) {
        CHECK((corner.position.x > 0) == (corner.u == 1));
        CHECK((corner.position.y > 0) == (corner.v == 1));
        CHECK(std::abs(std::hypot(corner.position.x, corner.position.y) - 1) < .001f);
    }

    for (const char *face : {"f 1 2 3", "f 1//1 2//1 3//1", "f 1/0 2/2 3/3", "f 1/1 2/2 3/9",
                             "f 1/1/2 2/2/1 3/3/1", "f 1/1 2/2", "f 1/1 1/1 1/1",
                             "f 1/1 3/3 2/2 4/4", "vt nan 0\nf 1/1 2/2 3/3"}) {
        CHECK(!skin::parseObj(square + face, mesh, error));
        CHECK(!error.empty() && mesh.size() == 2);
    }
    CHECK(!skin::parseObj(std::string(skin::maxObjBytes + 1, ' '), mesh, error));
    CHECK(!skin::parseObj(std::string(8193, ' '), mesh, error));
    std::string hugeFace = "f";
    for (int i = 0; i < 33; ++i) hugeFace += " 1/1";
    CHECK(!skin::parseObj(square + hugeFace, mesh, error));

    const Image grid{2, 2, {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 0}};
    std::vector<uint8_t> pixels;
    const auto pixel = [&](int x, int y) {
        const auto start = pixels.begin() + (y * 100 + x) * 4;
        return std::vector<uint8_t>(start, start + 4);
    };
    const skin::Camera front{0, 0, 3};
    CHECK(skin::render(mesh, grid, front, false, 100, 100, pixels));
    if (pixels.size() == 100 * 100 * 4) {
        CHECK(pixel(40, 40) == (std::vector<uint8_t>{255, 0, 0, 255}));
        CHECK(pixel(60, 40) == (std::vector<uint8_t>{0, 255, 0, 255}));
        CHECK(pixel(40, 60) == (std::vector<uint8_t>{0, 0, 255, 255}));
        CHECK(pixel(60, 60) == (std::vector<uint8_t>{255, 255, 0, 255}));
    }

    const auto flatPixels = pixels;
    for (auto &triangle : mesh) for (auto &corner : triangle) {
        corner.u += 2;
        corner.v -= 1;
    }
    CHECK(skin::render(mesh, grid, front, false, 100, 100, pixels) && pixels == flatPixels);

    const skin::Triangle far{{{{-.6f, -.6f, 0}, .25f, .75f},
                              {{.6f, -.6f, 0}, .25f, .75f},
                              {{0, .6f, 0}, .25f, .75f}}};
    auto near = far;
    for (auto &corner : near) {
        corner.position.z = .5f;
        corner.u = .75f;
    }
    CHECK(skin::render({near, far}, grid, front, false, 100, 100, pixels));
    const auto depthPixels = pixels;
    CHECK(skin::render({far, near}, grid, front, false, 100, 100, pixels) && pixels == depthPixels);
    CHECK(pixel(50, 50) == (std::vector<uint8_t>{0, 255, 0, 255}));

    auto angled = far;
    angled[0].u = angled[1].u = 0;
    angled[2] = {{0, .4f, .9f}, 1, .75f};
    const Image stripe{5, 1, {0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0, 0, 255, 0, 0}};
    CHECK(skin::render({angled}, stripe, front, false, 100, 100, pixels));
    // Here screen-linear U is about .53 while perspective-correct U is about .61.
    CHECK(pixel(50, 49) == (std::vector<uint8_t>{255, 0, 0, 255}));
    CHECK(!skin::render(mesh, grid, front, true, skin::maxRenderSide + 1, 100, pixels));

    const std::string concave =
        "v -1 -1 0\nv 1 -1 0\nv 1 1 0\nv 0 0 0\nv -1 1 0\nvt .25 .75\nf 1/1 2/1 3/1 4/1 5/1\n";
    CHECK(skin::parseObj(concave, mesh, error) && mesh.size() == 3);
    CHECK(skin::render(mesh, grid, front, false, 100, 100, pixels));
    CHECK(pixel(50, 40)[0] < 40 && pixel(50, 55)[0] == 255);
    CHECK(!skin::render(skin::Mesh(40000, near), grid, front, false, 640, 640, pixels));
}

void testSkinLibrary() {
    TempDir tmp;
    const Paths paths = findPaths(tmp.path());
    const auto bundle = fs::path(tmp.path()) / "local-skins";
    const auto source = bundle / "Example";
    const auto obj = source / "model.obj";
    const auto png = source / "texture.png";
    const std::string triangle = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/1 2/1 3/1\n";
    std::string error;
    std::vector<skin::Preview> entries, reopened;
    skin::Mesh mesh;
    Image image;

    CHECK(skin::readPreviews(paths, entries, error) && entries.empty());
    CHECK(skin::readPreviewBundle(bundle, false, entries, error) && entries.empty());
    CHECK(!skin::readPreviewBundle(bundle, true, entries, error) && !error.empty());
    CHECK(writeFile(obj, triangle));
    CHECK(skin::addPreview(paths, {"Neutral", obj, {}}, entries, error) && entries.size() == 1);
    CHECK(skin::readPreviews(paths, reopened, error) && reopened.size() == 1);
    if (reopened.size() != 1) return;
    CHECK(reopened.front().name == "Neutral" && reopened.front().model == obj && reopened.front().texture.empty());
    CHECK(skin::loadPreview(reopened.front(), mesh, image, error) && mesh.size() == 1 && image.w == 1);
    CHECK(!skin::addPreview(paths, {"Neutral", obj, {}}, entries, error));
    CHECK(!skin::addPreview(paths, {"##", obj, {}}, entries, error));
    CHECK(writeFile(png, "invalid image"));
    CHECK(!skin::addPreview(paths, {"Wrong image", obj, png}, entries, error) && error.find("texture") != std::string::npos);
    CHECK(skin::readPreviewBundle(bundle, true, entries, error) && entries.size() == 1);
    if (entries.size() != 1) return;
    CHECK(entries.front().bundled && entries.front().texture == png);
    CHECK(!skin::loadPreview(entries.front(), mesh, image, error) && error.find("texture") != std::string::npos);
    CHECK(removeRegularFile(png));
    fs::create_symlink(obj, png);
    CHECK(skin::readPreviewBundle(bundle, true, entries, error) && entries.size() == 1);
    CHECK(!skin::loadPreview(entries.front(), mesh, image, error) && error.find("regular file") != std::string::npos);
    CHECK(removeRegularFile(obj));
    CHECK(!skin::loadPreview(reopened.front(), mesh, image, error) && error.find("OBJ") != std::string::npos);
    CHECK(skin::removePreview(paths, "Neutral", entries, error) && entries.empty());
    CHECK(skin::readPreviews(paths, reopened, error) && reopened.empty());
    const auto file = paths.data / "skin-library.json";
    CHECK(writeFile(file, "[[[[[[[]]]]]]]"));
    CHECK(!skin::readPreviews(paths, reopened, error));
    CHECK(writeFile(obj, triangle));
    CHECK(!skin::addPreview(paths, {"Still malformed", obj, {}}, entries, error));
    CHECK(slurp(file) == "[[[[[[[]]]]]]]");
}
