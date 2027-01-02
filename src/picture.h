// Pictures, and skies made from them.
#pragma once

#include "files.h"

#include <array>

struct Picture {
    int w = 0, h = 0;
    std::vector<unsigned char> px;  // RGBA
    const unsigned char *at(int x, int y) const { return &px[size_t(y * w + x) * 4]; }
    unsigned char *at(int x, int y) { return &px[size_t(y * w + x) * 4]; }
};
Picture readPicture(const fs::path &file);  // PNG, JPG, TGA, BMP, HDR; throws Fail
Picture decodePicture(const std::string &data, const std::string &name);
Picture resized(const Picture &p, int w, int h);
Picture smaller(const Picture &p, int most);  // as it is when it is small enough
std::string png(const Picture &p);

// Six square faces as seen from inside: front is ahead, right to the right.
struct Cube {
    enum Face { Front, Back, Left, Right, Up, Down };
    static const char *name(int face);
    std::array<Picture, 6> faces;
    int size() const { return faces[0].w; }
    void turn(int face, int quarters);  // to the right
    std::vector<std::pair<std::string, std::string>> files() const;  // sky/front.png ...
    Cube small(int size) const;
    // What a camera sees: yaw to the right, pitch up, field of view, in radians.
    Picture view(int w, int h, float yaw, float pitch, float fov, float brightness, const std::array<int, 3> &tint) const;
};
// From one panorama or 4 x 3 cross, six pictures, or a zip with six.
Cube importSky(const std::vector<fs::path> &files);
Cube loadSky(const fs::path &folder);
int faceOf(const std::string &fileName);  // -1: the name does not say

// Skies drawn by Olive itself.
struct DrawnSky { const char *id, *name, *about; };
const std::vector<DrawnSky> &drawnSkies();
Cube drawSky(const std::string &id, int size);
