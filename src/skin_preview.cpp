#include "skin_preview.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace skin {
namespace {
constexpr size_t maxElements = 100000;
constexpr size_t maxTriangles = 40000;
constexpr size_t maxCorners = 32;

Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Point operator*(Point a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Point cross(Point a, Point b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

bool fit(Mesh &mesh) {
    Point low = mesh.front()[0].position, high = low;
    for (const auto &triangle : mesh) for (const auto &corner : triangle) {
        const Point p = corner.position;
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    const Point center{(low.x + high.x) * .5f, (low.y + high.y) * .5f, (low.z + high.z) * .5f};
    float radiusSquared = 0;
    for (auto &triangle : mesh) for (auto &corner : triangle) {
        corner.position = corner.position - center;
        radiusSquared = std::max(radiusSquared, dot(corner.position, corner.position));
    }
    if (radiusSquared <= 0) return false;
    const float scale = 1.f / std::sqrt(radiusSquared);
    for (auto &triangle : mesh) for (auto &corner : triangle)
        corner.position = corner.position * scale;

    // Exporters sometimes leave zero-area faces at poles and seams.
    mesh.erase(std::remove_if(mesh.begin(), mesh.end(), [](const Triangle &face) {
        const Point normal = cross(face[1].position - face[0].position, face[2].position - face[0].position);
        return dot(normal, normal) == 0;
    }), mesh.end());
    return !mesh.empty();
}

bool index(std::string_view token, size_t count, size_t &result) {
    const bool relative = !token.empty() && token.front() == '-';
    if (relative) token.remove_prefix(1);
    if (token.empty() || token.size() > 6) return false;
    size_t number = 0;
    for (const char digit : token) {
        if (digit < '0' || digit > '9') return false;
        number = number * 10 + size_t(digit - '0');
    }
    if (number == 0 || number > count) return false;
    result = relative ? count - number : number - 1;
    return true;
}

bool number(std::istream &row, float &out, float limit) {
    return bool(row >> out) && std::isfinite(out) && std::abs(out) <= limit;
}

struct Pair { double x, y; };
double edge(Pair a, Pair b, Pair p) {
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

bool addFace(const std::vector<Corner> &corners, Mesh &mesh) {
    if (corners.size() == 3) {
        mesh.push_back({corners[0], corners[1], corners[2]});
        return true;
    }

    // Project the polygon onto its dominant plane and cut off ears, keeping
    // each corner's original UV. This also handles simple concave faces.
    Point normal{};
    for (size_t i = 1; i + 1 < corners.size(); ++i) {
        const auto n = cross(corners[i].position - corners[0].position,
                             corners[i + 1].position - corners[0].position);
        normal = {normal.x + n.x, normal.y + n.y, normal.z + n.z};
    }
    const float x = std::abs(normal.x), y = std::abs(normal.y), z = std::abs(normal.z);
    const int axis = x >= y && x >= z ? 0 : (y >= z ? 1 : 2);
    std::array<Pair, maxCorners> plane{};
    std::vector<size_t> ring;
    for (size_t i = 0; i < corners.size(); ++i) {
        const auto p = corners[i].position;
        plane[i] = axis == 0 ? Pair{p.y, p.z} : (axis == 1 ? Pair{p.z, p.x} : Pair{p.x, p.y});
        ring.push_back(i);
    }
    const float direction = axis == 0 ? normal.x : (axis == 1 ? normal.y : normal.z);
    if (direction == 0) return false;
    const double sign = direction > 0 ? 1 : -1;
    while (ring.size() > 3) {
        bool cut = false;
        for (size_t i = 0; i < ring.size(); ++i) {
            const size_t a = ring[(i + ring.size() - 1) % ring.size()];
            const size_t b = ring[i];
            const size_t c = ring[(i + 1) % ring.size()];
            if (sign * edge(plane[a], plane[b], plane[c]) <= 0) continue;
            const auto occupied = std::any_of(ring.begin(), ring.end(), [&](size_t p) {
                return p != a && p != b && p != c &&
                       sign * edge(plane[a], plane[b], plane[p]) >= 0 &&
                       sign * edge(plane[b], plane[c], plane[p]) >= 0 &&
                       sign * edge(plane[c], plane[a], plane[p]) >= 0;
            });
            if (occupied) continue;
            mesh.push_back({corners[a], corners[b], corners[c]});
            ring.erase(ring.begin() + i);
            cut = true;
            break;
        }
        if (!cut) return false;
    }
    mesh.push_back({corners[ring[0]], corners[ring[1]], corners[ring[2]]});
    return true;
}

// Beveled rectangular cross-sections along X form the caster's silhouette.
using Ring = std::array<Point, 8>;
Ring panel(float x, float center, float height, float width, float bevel) {
    const float top = center + height, bottom = center - height;
    return {{{x, top, -width + bevel}, {x, top, width - bevel},
             {x, top - bevel, width}, {x, bottom + bevel, width},
             {x, bottom, width - bevel}, {x, bottom, -width + bevel},
             {x, bottom + bevel, -width}, {x, top - bevel, -width}}};
}

void quad(Mesh &mesh, Point a, Point b, Point c, Point d, float u0 = 0, float u1 = 1) {
    const Corner first{a, u0, 1}, second{b, u1, 1}, third{c, u1, 0}, fourth{d, u0, 0};
    mesh.push_back({first, second, third});
    mesh.push_back({first, third, fourth});
}

void shell(Mesh &mesh, std::initializer_list<Ring> sections) {
    const auto first = sections.begin(), last = sections.end() - 1;
    const float length = (*last)[0].x - (*first)[0].x;
    for (auto a = first; a != last; ++a) {
        const auto &b = *(a + 1);
        for (size_t i = 0; i < a->size(); ++i) {
            const size_t next = (i + 1) % a->size();
            quad(mesh, (*a)[i], b[i], b[next], (*a)[next],
                 ((*a)[i].x - (*first)[0].x) / length, (b[i].x - (*first)[0].x) / length);
        }
    }
    for (const auto *end : {first, last}) {
        const auto corner = [&](size_t i) { return Corner{(*end)[i], float(i) / 8, i < 4 ? 1.f : 0.f}; };
        for (size_t i = 1; i + 1 < end->size(); ++i) mesh.push_back({corner(0), corner(i), corner(i + 1)});
    }
}
} // namespace

bool parseObj(std::string_view text, Mesh &out, std::string &error) {
    if (text.size() > maxObjBytes) {
        error = "OBJ exceeds 8 MiB.";
        return false;
    }
    std::vector<Point> positions;
    std::vector<std::array<float, 2>> uv;
    size_t normals = 0;
    Mesh mesh;
    for (size_t line = 1; !text.empty(); ++line) {
        const auto end = text.find('\n');
        auto record = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        const auto fail = [&](const char *why) {
            error = "OBJ line " + std::to_string(line) + ": " + why;
            return false;
        };
        if (record.size() > 8192) return fail("line is too long.");
        record = record.substr(0, record.find('#'));
        const auto first = record.find_first_not_of(" \t\r");
        if (first == record.npos) continue;
        std::istringstream row{std::string(record.substr(first))};
        row.imbue(std::locale::classic());
        std::string tag;
        row >> tag;
        if (tag == "v" || tag == "vn") {
            Point value{};
            if (!number(row, value.x, 1e9f) || !number(row, value.y, 1e9f) || !number(row, value.z, 1e9f))
                return fail("invalid position or normal.");
            if (tag == "vn") {
                if (++normals > maxElements) return fail("too many normals.");
            } else {
                if (positions.size() >= maxElements) return fail("too many vertices.");
                positions.push_back(value);
            }
        } else if (tag == "vt") {
            std::array<float, 2> value{};
            if (!number(row, value[0], 1024) || !number(row, value[1], 1024))
                return fail("expected two UV coordinates within ±1024.");
            if (uv.size() >= maxElements) return fail("too many UV coordinates.");
            uv.push_back(value);
        } else if (tag == "f") {
            std::vector<Corner> corners;
            std::string token;
            while (row >> token) {
                const std::string_view reference(token);
                const auto slash = reference.find('/');
                if (slash == reference.npos) return fail("every face corner needs a UV index.");
                const auto second = reference.find('/', slash + 1);
                size_t vertex, texcoord, normal;
                if (!index(reference.substr(0, slash), positions.size(), vertex) ||
                    !index(reference.substr(slash + 1, second == reference.npos ? second : second - slash - 1),
                           uv.size(), texcoord) ||
                    (second != reference.npos && !index(reference.substr(second + 1), normals, normal)))
                    return fail("invalid vertex, UV or normal index.");
                if (corners.size() >= maxCorners) return fail("triangulate faces with more than 32 corners.");
                corners.push_back({positions[vertex], uv[texcoord][0], uv[texcoord][1]});
            }
            if (corners.size() < 3) return fail("a face needs at least three corners.");
            if (mesh.size() + corners.size() - 2 > maxTriangles) return fail("exceeds 40,000 triangles.");
            if (!addFace(corners, mesh)) return fail("couldn't triangulate this face. Export triangulated faces.");
        }
        // Object/group/material and other records are metadata we never resolve.
    }
    if (mesh.empty() || !fit(mesh)) {
        error = "OBJ has no drawable UV-mapped faces.";
        return false;
    }
    out = std::move(mesh);
    error.clear();
    return true;
}

Mesh arcCaster() {
    Mesh mesh;
    shell(mesh, {panel(-2.1f, .10f, .32f, .25f, .14f), panel(-1.63f, .23f, .42f, .41f, .17f),
                 panel(-.88f, .28f, .50f, .47f, .19f), panel(.72f, .28f, .50f, .47f, .19f),
                 panel(1.34f, .26f, .33f, .31f, .12f), panel(1.95f, .25f, .29f, .25f, .11f)});
    shell(mesh, {panel(-1.14f, -.57f, .48f, .19f, .11f), panel(-.91f, -.65f, .47f, .26f, .11f),
                 panel(-.57f, -.57f, .49f, .26f, .12f), panel(-.30f, -.32f, .31f, .23f, .09f)});
    shell(mesh, {panel(-.96f, .70f, .13f, .18f, .08f), panel(-.75f, .79f, .13f, .25f, .08f),
                 panel(.20f, .79f, .13f, .25f, .08f), panel(.46f, .70f, .12f, .17f, .07f)});
    shell(mesh, {panel(1.72f, .25f, .29f, .26f, .13f), panel(1.89f, .25f, .36f, .34f, .15f),
                 panel(2.24f, .25f, .35f, .33f, .15f), panel(2.37f, .25f, .25f, .24f, .11f)});
    fit(mesh);
    return mesh;
}

Image sampleSkin() {
    Image image{256, 128, {}};
    for (int y = 0; y < image.h; ++y) for (int x = 0; x < image.w; ++x) {
        const int stripe = (x + y / 2) % 128;
        const bool plate = (y >= 16 && y < 112) && (stripe >= 10 && stripe < 104);
        const bool accent = stripe >= 104 && stripe < 114;
        const bool pale = stripe >= 117 && stripe < 121;
        const int grid = y % 16 == 0 || x % 32 == 0 ? -9 : 0;
        const std::array<int, 3> color = accent ? std::array<int, 3>{250, 148, 79}
            : pale ? std::array<int, 3>{167, 229, 222} : plate ? std::array<int, 3>{34, 123, 132}
            : std::array<int, 3>{24, 43, 62};
        for (int channel : color) image.rgb.push_back(static_cast<uint8_t>(channel + grid));
    }
    return image;
}

bool render(const Mesh &mesh, const Image &image, const Camera &camera, bool shade,
            int width, int height, std::vector<uint8_t> &rgba) {
    if (width <= 0 || height <= 0 || width > maxRenderSide || height > maxRenderSide ||
        image.w <= 0 || image.h <= 0 || image.rgb.size() != size_t(image.w) * image.h * 3)
        return false;

    const size_t pixels = size_t(width) * height;
    rgba.resize(pixels * 4);
    for (int y = 0; y < height; ++y) {
        const int level = 27 - 12 * y / height;
        for (int x = 0; x < width; ++x) {
            auto *pixel = rgba.data() + (size_t(y) * width + x) * 4;
            pixel[0] = level;
            pixel[1] = level + 4;
            pixel[2] = level + 11;
            pixel[3] = 255;
        }
    }
    std::vector<float> depth(pixels, 0.f);
    const float cy = std::cos(camera.yaw), sy = std::sin(camera.yaw);
    const float cp = std::cos(camera.pitch), sp = std::sin(camera.pitch);
    const float distance = std::clamp(camera.distance, 1.38f, 6.5f);
    const float focal = std::min(width * .86f, height * 1.48f);
    constexpr size_t maxCandidates = 14000000;
    size_t candidates = 0;
    struct Projected { Point view; Pair screen; double reciprocal, u, v; };
    for (const auto &triangle : mesh) {
        std::array<Projected, 3> points;
        for (size_t i = 0; i < 3; ++i) {
            const auto &corner = triangle[i];
            const auto p = corner.position;
            const float rotatedZ = -sy * p.x + cy * p.z;
            const Point view{cy * p.x + sy * p.z, cp * p.y - sp * rotatedZ, sp * p.y + cp * rotatedZ};
            const double inverse = 1.0 / (distance - view.z);
            points[i] = {view, {width * .5 + focal * view.x * inverse, height * .5 - focal * view.y * inverse},
                         inverse, corner.u * inverse, corner.v * inverse};
        }
        const auto &[a, b, c] = points;
        const double area = edge(a.screen, b.screen, c.screen);
        if (std::abs(area) < 1e-8) continue;
        const int left = std::max(0, int(std::floor(std::min({a.screen.x, b.screen.x, c.screen.x}))));
        const int right = std::min(width, int(std::ceil(std::max({a.screen.x, b.screen.x, c.screen.x}))));
        const int top = std::max(0, int(std::floor(std::min({a.screen.y, b.screen.y, c.screen.y}))));
        const int bottom = std::min(height, int(std::ceil(std::max({a.screen.y, b.screen.y, c.screen.y}))));
        if (left >= right || top >= bottom) continue;
        candidates += size_t(right - left) * (bottom - top);
        if (candidates > maxCandidates) return false;

        Point normal = cross(b.view - a.view, c.view - a.view);
        if (area > 0) normal = normal * -1;
        const float light = shade ? .57f + .43f * std::clamp(dot(normal, {-.27f, .53f, .80f}) /
                                      std::sqrt(dot(normal, normal)), 0.f, 1.f) : 1.f;
        for (int y = top; y < bottom; ++y) for (int x = left; x < right; ++x) {
            const Pair pixel{x + .5, y + .5};
            const double wa = edge(b.screen, c.screen, pixel) / area;
            const double wb = edge(c.screen, a.screen, pixel) / area;
            const double wc = 1 - wa - wb;
            if (std::min({wa, wb, wc}) < -1e-8) continue;
            const double inverse = wa * a.reciprocal + wb * b.reciprocal + wc * c.reciprocal;
            const size_t offset = size_t(y) * width + x;
            if (float(inverse) <= depth[offset]) continue;
            depth[offset] = float(inverse);
            const double u = (wa * a.u + wb * b.u + wc * c.u) / inverse;
            const double v = (wa * a.v + wb * b.v + wc * c.v) / inverse;
            // OBJ v=0 is the bottom row. UVs outside the unit square tile.
            const int tx = std::min(image.w - 1, int((u - std::floor(u)) * image.w));
            const int ty = std::min(image.h - 1, int((1 - (v - std::floor(v))) * image.h));
            const auto *color = image.rgb.data() + (size_t(ty) * image.w + tx) * 3;
            for (int channel = 0; channel < 3; ++channel)
                rgba[offset * 4 + channel] = uint8_t(std::lround(color[channel] * light));
        }
    }
    return true;
}
} // namespace skin
