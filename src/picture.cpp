#include "picture.h"

#include "zip.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#define STBI_MAX_DIMENSIONS 32768
#define STBI_NO_STDIO
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <future>
#include <map>

// The six sides at the same time; what goes wrong in one comes out here.
static void sides(const std::function<void(int)> &side) {
    std::vector<std::future<void>> jobs;
    for (int f = 0; f < 6; f++) jobs.push_back(std::async(std::launch::async, side, f));
    for (auto &j : jobs) j.wait();
    for (auto &j : jobs) j.get();
}
static constexpr float kPi = 3.14159265358979f;

Picture decodePicture(const std::string &data, const std::string &name) {
    auto bytes = reinterpret_cast<const stbi_uc *>(data.data());
    int w = 0, h = 0, n = 0;
    if (data.size() > 1u << 30 || !stbi_info_from_memory(bytes, int(data.size()), &w, &h, &n)) throw Fail(name + " is not a picture Olive can read (PNG, JPG, TGA, BMP or HDR).");
    if (uint64_t(w) * uint64_t(h) > 300000000) throw Fail(name + " is too large: " + std::to_string(w) + " x " + std::to_string(h) + ".");
    stbi_uc *px = stbi_load_from_memory(bytes, int(data.size()), &w, &h, &n, 4);
    if (!px) throw Fail(name + " is damaged: " + stbi_failure_reason() + ".");
    Picture p{w, h, {px, px + size_t(w) * size_t(h) * 4}};
    stbi_image_free(px);
    return p;
}
Picture readPicture(const fs::path &file) {
    std::string data;
    if (!readFile(file, data, 1u << 30)) throw Fail("Could not read " + text(file) + ".");
    return decodePicture(data, text(file.filename()));
}

// Each pixel is the average of what it covers; between pixels when it gets larger.
Picture resized(const Picture &p, int w, int h) {
    if (p.w == w && p.h == h) return p;
    struct Part { int from; std::vector<float> weight; };
    auto parts = [](int have, int want) {
        std::vector<Part> out;
        const float step = float(have) / float(want), reach = std::max(step, 1.0f);
        for (int i = 0; i < want; i++) {
            const float mid = (float(i) + 0.5f) * step - 0.5f;
            const int a = std::max(0, int(std::ceil(mid - reach))), b = std::min(have - 1, int(std::floor(mid + reach)));
            Part part{a, {}};
            float sum = 0;
            for (int k = a; k <= b; k++) part.weight.push_back(std::max(0.0f, 1 - std::fabs(float(k) - mid) / reach)), sum += part.weight.back();
            for (float &v : part.weight) v /= sum > 0 ? sum : 1;
            out.push_back(part);
        }
        return out;
    };
    const auto xs = parts(p.w, w), ys = parts(p.h, h);
    std::vector<float> rows(size_t(w) * size_t(p.h) * 4);
    for (int y = 0; y < p.h; y++)
        for (int x = 0; x < w; x++)
            for (int c = 0; c < 4; c++) {
                float v = 0;
                for (size_t k = 0; k < xs[size_t(x)].weight.size(); k++) v += p.at(xs[size_t(x)].from + int(k), y)[c] * xs[size_t(x)].weight[k];
                rows[(size_t(y) * size_t(w) + size_t(x)) * 4 + size_t(c)] = v;
            }
    Picture out{w, h, std::vector<unsigned char>(size_t(w) * size_t(h) * 4)};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int c = 0; c < 4; c++) {
                float v = 0;
                for (size_t k = 0; k < ys[size_t(y)].weight.size(); k++) v += rows[(size_t(ys[size_t(y)].from + int(k)) * size_t(w) + size_t(x)) * 4 + size_t(c)] * ys[size_t(y)].weight[k];
                out.at(x, y)[c] = (unsigned char)std::clamp(v + 0.5f, 0.0f, 255.0f);
            }
    return out;
}
Picture smaller(const Picture &p, int most) {
    const int side = std::max(p.w, p.h);
    return side <= most ? p : resized(p, std::max(1, p.w * most / side), std::max(1, p.h * most / side));
}
std::string png(const Picture &p) {
    std::string out;
    stbi_write_png_to_func([](void *to, void *data, int n) { static_cast<std::string *>(to)->append(static_cast<char *>(data), size_t(n)); }, &out, p.w, p.h, 4, p.px.data(), p.w * 4);
    if (out.empty()) throw Fail("The picture could not be packed.");
    return out;
}

// --- cubes -------------------------------------------------------------------------------

const char *Cube::name(int f) { static const char *const n[] = {"front", "back", "left", "right", "up", "down"}; return n[f]; }

using V3 = std::array<float, 3>;
static V3 direction(int face, float u, float v) {
    V3 d = face == Cube::Front ? V3{u, -v, 1} : face == Cube::Back ? V3{-u, -v, -1} : face == Cube::Right ? V3{1, -v, -u}
         : face == Cube::Left ? V3{-1, -v, u} : face == Cube::Up ? V3{u, 1, v} : V3{u, -1, -v};
    const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (float &x : d) x /= n;
    return d;
}
static int meets(const V3 &d, float &u, float &v) {
    const float ax = std::fabs(d[0]), ay = std::fabs(d[1]), az = std::fabs(d[2]);
    float m;
    int face;
    if (az >= ax && az >= ay) face = d[2] > 0 ? Cube::Front : Cube::Back, u = d[2] > 0 ? d[0] : -d[0], v = -d[1], m = az;
    else if (ax >= ay) face = d[0] > 0 ? Cube::Right : Cube::Left, u = d[0] > 0 ? -d[2] : d[2], v = -d[1], m = ax;
    else face = d[1] > 0 ? Cube::Up : Cube::Down, u = d[0], v = d[1] > 0 ? d[2] : -d[2], m = ay;
    m = std::max(m, 1e-6f);
    u = (u / m + 1) / 2, v = (v / m + 1) / 2;
    return face;
}

int faceOf(const std::string &fileName) {
    std::string stem = lower(fileName.substr(fileName.find_last_of("/\\") + 1));
    stem = stem.substr(0, stem.rfind('.'));
    static const std::vector<std::vector<std::string>> names = {
        {"ft", "front", "pz", "posz", "f"}, {"bk", "back", "nz", "negz", "b"}, {"lf", "left", "nx", "negx", "l"},
        {"rt", "right", "px", "posx", "r"}, {"up", "top", "py", "posy", "u"}, {"dn", "down", "bottom", "ny", "negy", "d"}};
    auto word = [](const std::string &w) {
        for (size_t i = 0; i < 6; i++) if (std::find(names[i].begin(), names[i].end(), w) != names[i].end()) return int(i);
        return -1;
    };
    std::vector<std::string> words(1);
    for (char c : stem) { if (c >= 'a' && c <= 'z') words.back() += c; else if (!words.back().empty()) words.push_back(""); }
    if (words.back().empty() && words.size() > 1) words.pop_back();
    for (size_t i = words.size(); i-- > 0;) if (int f = word(words[i]); f >= 0) return f;
    for (const char *end : {"front", "back", "left", "right", "down", "bottom", "top", "posx", "negx", "posy", "negy", "posz", "negz", "ft", "bk", "lf", "rt", "up", "dn"})
        if (endsWith(words.back(), end)) return word(end);
    return -1;
}

void Cube::turn(int face, int quarters) {
    for (int q = 0; q < (quarters % 4 + 4) % 4; q++) {
        const Picture p = faces[size_t(face)];
        Picture &out = faces[size_t(face)];
        for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) std::copy_n(p.at(x, y), 4, out.at(p.h - 1 - y, x));
    }
}

// How much two faces differ along the edge they share; `quarters`: as if `a` were turned.
static float seam(const Cube &cube, int a, int quarters, int b) {
    const int steps = 128, size = cube.size();
    const V3 mid = direction(b, 0, 0);
    const float inner = 1 - 1 / float(size), over = 1 + 2 / float(size);
    std::pair<float, float> edge;
    float best = -9;
    for (auto e : {std::pair<float, float>{0, -inner}, {0, inner}, {-inner, 0}, {inner, 0}}) {
        const V3 d = direction(a, e.first, e.second);
        const float near = d[0] * mid[0] + d[1] * mid[1] + d[2] * mid[2];
        if (near > best) best = near, edge = e;
    }
    auto at = [&](float t) { return std::clamp(int(t * float(size)), 0, size - 1); };
    float sum = 0;
    for (int i = 0; i < steps; i++) {
        const float t = ((float(i) + 0.5f) / steps * 2 - 1) * inner;
        float u = edge.first == 0 ? t : edge.first, v = edge.first == 0 ? edge.second : t, x, y;
        const int f = meets(direction(a, u * (edge.first == 0 ? 1 : over), v * (edge.first == 0 ? over : 1)), x, y);
        const unsigned char *other = cube.faces[size_t(f)].at(at(x), at(y));
        for (int q = 0; q < quarters; q++) { const float w = u; u = v, v = -w; }
        const unsigned char *own = cube.faces[size_t(a)].at(at((u + 1) / 2), at((v + 1) / 2));
        for (int c = 0; c < 3; c++) sum += std::fabs(float(own[c]) - float(other[c])) / 3;
    }
    return sum / steps;
}
// Programs differ in which side is left and how the top and bottom lie. Changed only where
// the edges then fit clearly better.
static void settle(Cube &cube) {
    const int sides[] = {Cube::Front, Cube::Right, Cube::Back, Cube::Left};
    auto clearly = [](float now, float before) { return now + 1 < before * 0.6f; };
    auto around = [&](const Cube &c) { float s = 0; for (int i = 0; i < 4; i++) s += seam(c, sides[i], 0, sides[(i + 1) % 4]); return s; };
    const float before = around(cube);
    std::swap(cube.faces[Cube::Left], cube.faces[Cube::Right]);
    if (!clearly(around(cube), before)) std::swap(cube.faces[Cube::Left], cube.faces[Cube::Right]);
    for (int cap : {Cube::Up, Cube::Down}) {
        float fit[4] = {};
        for (int q = 0; q < 4; q++) for (int s : sides) fit[q] += seam(cube, cap, q, s);
        const int best = int(std::min_element(fit, fit + 4) - fit);
        if (clearly(fit[best], fit[0])) cube.turn(cap, best);
    }
}

static int faceSize(int wanted) { return std::clamp(wanted, 64, 2048); }  // the engine draws no larger one
// One of six: made small at once, so that six large ones are never held together.
static Picture side(const std::string &data, const std::string &name) {
    int w = 0, h = 0, n = 0;
    if (stbi_info_from_memory(reinterpret_cast<const stbi_uc *>(data.data()), int(std::min<size_t>(data.size(), 1u << 30)), &w, &h, &n) && std::max(w, h) > 8192)
        throw Fail(name + " is too large: " + std::to_string(w) + " x " + std::to_string(h) + ". 8192 x 8192 is the most.");
    Picture p = decodePicture(data, name);
    return p.w == p.h && p.w > 2048 ? resized(p, 2048, 2048) : p;
}
static Picture side(const fs::path &file) {
    std::string data;
    if (!readFile(file, data, 1u << 30)) throw Fail("Could not read " + text(file) + ".");
    return side(data, text(file.filename()));
}
static Cube sixFaces(std::array<Picture, 6> six) {
    int size = 0;
    for (auto &p : six) {
        if (p.w != p.h) throw Fail("The six pictures have to be square; one is " + std::to_string(p.w) + " x " + std::to_string(p.h) + ".");
        size = std::max(size, p.w);
    }
    Cube c;
    sides([&](int f) { c.faces[size_t(f)] = resized(six[size_t(f)], faceSize(size), faceSize(size)); });
    return c;
}
static Cube panorama(const Picture &p) {
    const int size = faceSize(p.w / 4);
    Cube c;
    sides([&](int f) {
            Picture out{size, size, std::vector<unsigned char>(size_t(size) * size_t(size) * 4)};
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++) {
                    const V3 d = direction(f, (float(x) + 0.5f) / float(size) * 2 - 1, (float(y) + 0.5f) / float(size) * 2 - 1);
                    const float px = (std::atan2(d[0], d[2]) / (2 * kPi) + 0.5f) * float(p.w) - 0.5f, py = (0.5f - std::asin(std::clamp(d[1], -1.0f, 1.0f)) / kPi) * float(p.h) - 0.5f;
                    const int x0 = int(std::floor(px)), y0 = int(std::floor(py));
                    const float fx = px - float(x0), fy = py - float(y0);
                    auto at = [&](int dx, int dy) { return p.at(((x0 + dx) % p.w + p.w) % p.w, std::clamp(y0 + dy, 0, p.h - 1)); };
                    for (int k = 0; k < 4; k++)
                        out.at(x, y)[k] = (unsigned char)((float(at(0, 0)[k]) * (1 - fx) + float(at(1, 0)[k]) * fx) * (1 - fy) + (float(at(0, 1)[k]) * (1 - fx) + float(at(1, 1)[k]) * fx) * fy + 0.5f);
                }
            c.faces[size_t(f)] = std::move(out);
        });
    return c;
}
static Cube cross(const Picture &p) {
    const int cell = p.w / 4;
    const int places[6][2] = {{1, 1}, {3, 1}, {0, 1}, {2, 1}, {1, 0}, {1, 2}};
    std::array<Picture, 6> six;
    for (size_t f = 0; f < 6; f++) {
        six[f] = {cell, cell, std::vector<unsigned char>(size_t(cell) * size_t(cell) * 4)};
        for (int y = 0; y < cell; y++) std::copy_n(p.at(places[f][0] * cell, places[f][1] * cell + y), size_t(cell) * 4, six[f].at(0, y));
    }
    return sixFaces(std::move(six));
}
static Cube fromZip(const fs::path &file) {
    const Zip zip(file);
    if (!zip.ok()) throw Fail("This zip cannot be read.");
    std::map<std::string, std::array<const Zip::Entry *, 6>> sets;
    for (auto &e : zip.entries()) {
        std::string name = lower(e.name);
        std::replace(name.begin(), name.end(), '\\', '/');
        const size_t dot = name.rfind('.');
        if (dot == std::string::npos) continue;
        const std::string end = name.substr(dot + 1);
        if (end != "png" && end != "jpg" && end != "jpeg" && end != "hdr" && end != "tga" && end != "bmp" && end != "tex") continue;
        const int face = faceOf(name);
        if (face < 0) continue;
        // What is left without the side's name is the same for the six of a set.
        const size_t slash = name.rfind('/', dot);
        const std::string folder = slash == std::string::npos ? "" : name.substr(0, slash), base = name.substr(slash == std::string::npos ? 0 : slash + 1, dot - (slash == std::string::npos ? 0 : slash + 1));
        const size_t at = base.find_last_not_of("abcdefghijklmnopqrstuvwxyz");
        sets[folder + "/" + (at == std::string::npos ? "" : base.substr(0, at))][size_t(face)] = &e;
    }
    const std::array<const Zip::Entry *, 6> *use = nullptr;
    for (bool sky : {true, false})
        for (auto &[name, set] : sets)
            if (!use && std::all_of(set.begin(), set.end(), [](auto *e) { return e; }) && (!sky || startsWith(name.substr(name.rfind('/') + 1), "sky"))) use = &set;
    if (!use) throw Fail("This zip has no six pictures named front, back, left, right, up and down (or ft, bk, lf, rt, up, dn).");
    std::array<Picture, 6> six;
    for (size_t i = 0; i < 6; i++) {
        std::string data;
        if (!zip.read(*(*use)[i], data, 256u << 20)) throw Fail((*use)[i]->name + " in it is damaged or too large.");
        six[i] = side(data, (*use)[i]->name);
    }
    return sixFaces(std::move(six));
}

Cube importSky(const std::vector<fs::path> &files) {
    Cube c;
    if (files.size() == 1) {
        const std::string end = lower(text(files[0].extension()));
        if (end != ".zip" && end != ".larpmod") {
            const Picture p = readPicture(files[0]);
            if (p.w == p.h * 2) return panorama(p);
            if (p.w * 3 == p.h * 4) return cross(p);
            throw Fail("One picture has to be a panorama (twice as wide as high) or a 4 x 3 cross; this one is " + std::to_string(p.w) + " x " + std::to_string(p.h) + ".");
        }
        c = fromZip(files[0]);
    } else if (files.size() == 6) {
        std::array<Picture, 6> six;
        for (auto &f : files) {
            const int face = faceOf(text(f.filename()));
            if (face < 0) throw Fail(text(f.filename()) + " does not say which side it is: name it front, back, left, right, up or down.");
            if (six[size_t(face)].w) throw Fail(std::string("Two pictures are for the side \"") + Cube::name(face) + "\".");
            six[size_t(face)] = side(f);
        }
        c = sixFaces(std::move(six));
    } else throw Fail("Choose one picture, six pictures or one zip; these are " + std::to_string(files.size()) + " files.");
    settle(c);
    return c;
}
Cube loadSky(const fs::path &folder) {
    std::array<Picture, 6> six;
    for (int f = 0; f < 6; f++) six[size_t(f)] = side(folder / (std::string(Cube::name(f)) + ".png"));
    return sixFaces(std::move(six));
}
std::vector<std::pair<std::string, std::string>> Cube::files() const {
    std::vector<std::pair<std::string, std::string>> out(6);
    sides([&](int f) { out[size_t(f)] = {std::string("sky/") + name(f) + ".png", png(faces[size_t(f)])}; });
    return out;
}
Cube Cube::small(int size_) const {
    Cube c;
    for (size_t f = 0; f < 6; f++) c.faces[f] = size() > size_ ? resized(faces[f], size_, size_) : faces[f];
    return c;
}
Picture Cube::view(int w, int h, float yaw, float pitch, float fov, float brightness, const std::array<int, 3> &tint) const {
    Picture out{w, h, std::vector<unsigned char>(size_t(w) * size_t(h) * 4, 255)};
    const float t = std::tan(fov / 2), sy = std::sin(yaw), cy = std::cos(yaw), sp = std::sin(pitch), cp = std::cos(pitch);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const float u = ((float(x) + 0.5f) / float(w) * 2 - 1) * t, v = (1 - (float(y) + 0.5f) / float(h) * 2) * t * float(h) / float(w);
            const float vy = v * cp + sp, vz = cp - v * sp;
            float fu, fv;
            const int f = meets({u * cy + vz * sy, vy, vz * cy - u * sy}, fu, fv);
            auto at = [&](float k) { return std::clamp(int(k * float(size())), 0, size() - 1); };
            const unsigned char *p = faces[size_t(f)].at(at(fu), at(fv));
            for (int c = 0; c < 3; c++) out.at(x, y)[c] = (unsigned char)std::min(255.0f, float(p[c]) * brightness * float(tint[size_t(c)]) / 255);
        }
    return out;
}

// --- drawn skies -------------------------------------------------------------------------

const std::vector<DrawnSky> &drawnSkies() {
    static const std::vector<DrawnSky> list = {{"clear-day", "Clear Day", "Deep blue with thin clouds"}, {"golden-hour", "Golden Hour", "Low sun, orange to violet"},
                                               {"pink-dusk", "Pink Dusk", "Soft pink clouds"},           {"starry-night", "Starry Night", "Stars and the Milky Way"},
                                               {"northern-lights", "Northern Lights", "Green and violet lights over stars"}};
    return list;
}

static float hash(int x, int y, int z) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFFF) / float(0xFFFFFF);
}
static float noise(const V3 &p) {
    const int x = int(std::floor(p[0])), y = int(std::floor(p[1])), z = int(std::floor(p[2]));
    auto ease = [](float t) { return t * t * (3 - 2 * t); };
    const float fx = ease(p[0] - float(x)), fy = ease(p[1] - float(y)), fz = ease(p[2] - float(z));
    float v = 0;
    for (int i = 0; i < 8; i++)
        v += hash(x + (i & 1), y + (i >> 1 & 1), z + (i >> 2)) * (i & 1 ? fx : 1 - fx) * (i & 2 ? fy : 1 - fy) * (i & 4 ? fz : 1 - fz);
    return v;
}
static float clouds(V3 p, int octaves) {
    float v = 0, part = 0.5f;
    for (int i = 0; i < octaves; i++, part *= 0.5f) {
        v += noise(p) * part;
        for (float &c : p) c = c * 2.03f + 17.1f;
    }
    return v;
}
static V3 mix(const V3 &a, const V3 &b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}
static float rise(float from, float to, float v) { const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f); return t * t * (3 - 2 * t); }

static V3 skyColour(const std::string &id, const V3 &d) {
    const float up = d[1];
    auto stars = [&](float share) {
        float light = 0;
        for (float scale : {90.0f, 190.0f}) {
            const V3 p{d[0] * scale, d[1] * scale, d[2] * scale};
            const int x = int(std::floor(p[0])), y = int(std::floor(p[1])), z = int(std::floor(p[2]));
            if (hash(x, y, z) > share) continue;
            const float dx = p[0] - float(x) - 0.3f - 0.4f * hash(x + 7, y, z), dy = p[1] - float(y) - 0.3f - 0.4f * hash(x, y + 7, z), dz = p[2] - float(z) - 0.3f - 0.4f * hash(x, y, z + 7);
            light += std::max(0.0f, 1 - std::sqrt(dx * dx + dy * dy + dz * dz) * 3.4f) * (0.35f + hash(x + 3, y + 5, z + 9));
        }
        return light * rise(-0.05f, 0.25f, up);
    };
    // Flat layers of cloud get thinner towards the horizon.
    const float flat = 1 / std::max(0.12f, up + 0.15f);
    const V3 layer{d[0] * flat * 2.2f, 3.7f, d[2] * flat * 2.2f};
    V3 c;
    if (id == "clear-day") {
        c = mix({0.72f, 0.84f, 0.94f}, {0.12f, 0.34f, 0.72f}, std::pow(std::max(0.0f, up), 0.55f));
        c = mix(c, {1, 1, 1}, rise(0.5f, 0.78f, clouds(layer, 6)) * 0.85f * rise(0.0f, 0.3f, up));
    } else if (id == "golden-hour") {
        const float sun = std::max(0.0f, d[0] * 0.0f + d[1] * 0.10f + d[2] * 0.995f);
        c = mix({0.98f, 0.55f, 0.22f}, {0.20f, 0.20f, 0.45f}, std::pow(std::max(0.0f, up), 0.5f) * 1.15f - sun * 0.25f);
        c = mix(c, {1.0f, 0.72f, 0.42f}, rise(0.48f, 0.8f, clouds(layer, 6)) * 0.7f * rise(0.0f, 0.25f, up));
        c = mix(c, {1.0f, 0.93f, 0.72f}, std::pow(sun, 60.0f) * 0.8f);
        if (sun > 0.9992f) c = {1, 0.98f, 0.9f};
    } else if (id == "pink-dusk") {
        c = mix({0.98f, 0.66f, 0.62f}, {0.36f, 0.30f, 0.62f}, std::pow(std::max(0.0f, up), 0.6f));
        c = mix(c, {1.0f, 0.78f, 0.86f}, rise(0.45f, 0.75f, clouds(layer, 6)) * 0.8f * rise(0.0f, 0.3f, up));
        c = mix(c, {1, 1, 1}, stars(0.008f) * 0.5f);
    } else {
        c = mix({0.05f, 0.07f, 0.13f}, {0.008f, 0.012f, 0.035f}, std::pow(std::max(0.0f, up), 0.5f));
        const float band = std::exp(-std::pow((d[0] * 0.62f + d[1] * 0.35f - d[2] * 0.70f) * 4.2f, 2.0f));
        const float dust = clouds({d[0] * 5, d[1] * 5, d[2] * 5}, 6);
        c = mix(c, {0.55f, 0.52f, 0.62f}, band * rise(0.35f, 0.8f, dust) * 0.55f * rise(-0.05f, 0.2f, up));
        const float s = stars(0.02f + band * 0.03f);
        for (float &v : c) v += s;
        if (id == "northern-lights") {
            const float around = std::atan2(d[0], d[2]);
            for (int k = 0; k < 3; k++) {
                const float line = 0.22f + 0.17f * float(k) + 0.10f * std::sin(around * 2 + float(k) * 2.1f) + 0.05f * std::sin(around * 5 + float(k));
                const float above = up - line, rays = 0.55f + 0.45f * noise({d[0] * 26 + float(k) * 9, 0, d[2] * 26});
                const float glow = (above < 0 ? std::exp(above * 45) : std::exp(-above * 5.5f)) * rays * (0.5f + 0.5f * std::sin(around + float(k) * 1.7f));
                const V3 tone = mix({0.15f, 0.95f, 0.50f}, {0.55f, 0.22f, 0.85f}, above * 3.2f);
                for (size_t i = 0; i < 3; i++) c[i] += tone[i] * glow * 0.55f;
            }
        }
    }
    // Below the horizon the land is in front; a calm colour for what shows.
    return up < 0 ? mix(c, {c[0] * 0.35f, c[1] * 0.35f, c[2] * 0.4f}, rise(0, 0.35f, -up)) : c;
}
Cube drawSky(const std::string &id, int size) {
    Cube c;
    sides([&](int f) {
            Picture p{size, size, std::vector<unsigned char>(size_t(size) * size_t(size) * 4, 255)};
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++) {
                    const V3 v = skyColour(id, direction(f, (float(x) + 0.5f) / float(size) * 2 - 1, (float(y) + 0.5f) / float(size) * 2 - 1));
                    // A little noise, or the smooth parts show steps.
                    const float grain = hash(x, y, f) - 0.5f;
                    for (size_t k = 0; k < 3; k++) p.at(x, y)[k] = (unsigned char)std::clamp(v[k] * 255 + grain + 0.5f, 0.0f, 255.0f);
                }
            c.faces[size_t(f)] = std::move(p);
        });
    return c;
}
