#pragma once

#include "ktx.h"

#include <array>
#include <string_view>

namespace skin {
constexpr size_t maxObjBytes = 8u << 20;
constexpr int maxRenderSide = 640;

struct Point { float x, y, z; };
struct Corner { Point position; float u, v; };
using Triangle = std::array<Corner, 3>;
using Mesh = std::vector<Triangle>;

struct Camera {
    float yaw = -.37f, pitch = .23f, distance = 2.85f;
};

bool parseObj(std::string_view text, Mesh &out, std::string &error);
Mesh arcCaster();
Image sampleSkin();

// The mesh is centered and fitted to a unit sphere by its builder. False means
// the view would exceed the raster workload limit or the dimensions are invalid.
bool render(const Mesh &mesh, const Image &image, const Camera &camera, bool shade,
            int width, int height, std::vector<uint8_t> &rgba);
}
