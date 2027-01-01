#include "ktx.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <memory>

namespace {
// PNG inflate can grow its buffer independently of the declared dimensions.
// Bound stb's allocations for each decode, including calls from GUI previews.
thread_local size_t imageAllocationLimit = 256u << 20;
void *allocateImage(size_t size) {
    return size <= imageAllocationLimit ? std::malloc(size) : nullptr;
}
void *resizeImageAllocation(void *data, size_t size) {
    return size <= imageAllocationLimit ? std::realloc(data, size) : nullptr;
}
struct ImageAllocationLimit {
    explicit ImageAllocationLimit(size_t limit) : previous(imageAllocationLimit) { imageAllocationLimit = limit; }
    ~ImageAllocationLimit() { imageAllocationLimit = previous; }
    size_t previous;
};
} // namespace

#define STB_IMAGE_IMPLEMENTATION
#define STBI_MAX_DIMENSIONS 16384
#define STBI_MALLOC(size) allocateImage(size)
#define STBI_REALLOC(data, size) resizeImageAllocation(data, size)
#define STBI_FREE(data) std::free(data)
#include "stb_image.h"

#include <cmath>
#include <cstring>

namespace {
const int kTable[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
int step(int table, int i) { int a = kTable[table][i & 1]; return i & 2 ? -a : a; }

struct Half { int table = 0; long error = 1L << 60; int idx[8] = {}; };

// The best table and indices for 8 pixels around one base colour.
Half fitHalf(const int px[8][3], const int base[3]) {
    static const int weight[3] = {2, 3, 1};
    Half best;
    for (int t = 0; t < 8; t++) {
        Half h;
        h.table = t;
        h.error = 0;
        for (int k = 0; k < 8 && h.error < best.error; k++) {
            long least = 1L << 60;
            for (int i = 0; i < 4; i++) {
                long e = 0;
                for (int j = 0; j < 3; j++) {
                    long d = clamp8(base[j] + step(t, i)) - px[k][j];
                    e += d * d * weight[j];
                }
                if (e < least) { least = e; h.idx[k] = i; }
            }
            h.error += least;
        }
        if (h.error < best.error) best = h;
    }
    return best;
}

void encodeBlock(const uint8_t p[16][3], uint8_t *out) {
    long best = 1L << 60;
    uint32_t hi = 0, lo = 0;
    for (int flip = 0; flip < 2; flip++) {
        int px[2][8][3], pos[2][8], n[2] = {0, 0};
        long sum[2][3] = {};
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++) {
                int g = flip ? y >= 2 : x >= 2, k = n[g]++;
                pos[g][k] = x * 4 + y;
                for (int j = 0; j < 3; j++) { px[g][k][j] = p[y * 4 + x][j]; sum[g][j] += p[y * 4 + x][j]; }
            }
        for (int diff = 0; diff < 2; diff++) {
            int q[2][3], c[2][3], levels = diff ? 31 : 15;
            bool ok = true;
            for (int g = 0; g < 2; g++)
                for (int j = 0; j < 3; j++) {
                    q[g][j] = int(double(sum[g][j]) / 8 * levels / 255 + .5);
                    c[g][j] = diff ? (q[g][j] << 3 | q[g][j] >> 2) : q[g][j] * 17;
                }
            for (int j = 0; diff && j < 3; j++) ok = ok && q[1][j] - q[0][j] >= -4 && q[1][j] - q[0][j] <= 3;
            if (!ok) continue;
            Half h[2] = {fitHalf(px[0], c[0]), fitHalf(px[1], c[1])};
            if (h[0].error + h[1].error >= best) continue;
            best = h[0].error + h[1].error;
            hi = uint32_t(h[0].table << 5 | h[1].table << 2 | diff << 1 | flip);
            for (int j = 0; j < 3; j++)
                hi |= uint32_t(diff ? (q[0][j] << 3 | ((q[1][j] - q[0][j]) & 7)) : (q[0][j] << 4 | q[1][j])) << (24 - 8 * j);
            lo = 0;
            for (int g = 0; g < 2; g++)
                for (int k = 0; k < 8; k++)
                    lo |= uint32_t(h[g].idx[k] >> 1) << (16 + pos[g][k]) | uint32_t(h[g].idx[k] & 1) << pos[g][k];
        }
    }
    for (int i = 0; i < 4; i++) { out[i] = uint8_t(hi >> (24 - 8 * i)); out[4 + i] = uint8_t(lo >> (24 - 8 * i)); }
}

void decodeBlock(const uint8_t *b, uint8_t p[16][3]) {
    uint32_t lo = uint32_t(b[4]) << 24 | uint32_t(b[5]) << 16 | uint32_t(b[6]) << 8 | b[7];
    int c[2][3], diff = b[3] >> 1 & 1, flip = b[3] & 1, table[2] = {b[3] >> 5, b[3] >> 2 & 7};
    for (int j = 0; j < 3; j++) {
        if (diff) {
            int q = b[j] >> 3, d = b[j] & 7, r = (q + (d > 3 ? d - 8 : d)) & 31;
            c[0][j] = q << 3 | q >> 2;
            c[1][j] = r << 3 | r >> 2;
        } else {
            c[0][j] = (b[j] >> 4) * 17;
            c[1][j] = (b[j] & 15) * 17;
        }
    }
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) {
            int g = flip ? y >= 2 : x >= 2, k = x * 4 + y, i = int((lo >> (16 + k) & 1) << 1 | (lo >> k & 1));
            for (int j = 0; j < 3; j++) p[y * 4 + x][j] = uint8_t(clamp8(c[g][j] + step(table[g], i)));
        }
}

uint32_t u32(const std::string &s, size_t i) { uint32_t v; std::memcpy(&v, s.data() + i, 4); return v; }
} // namespace

bool readFormat(const std::string &k, SkyFormat &out) {
    if (k.size() < 68 || k.compare(0, 12, std::string("\xABKTX 11\xBB\r\n\x1A\n", 12)) != 0 || u32(k, 12) != 0x04030201) return false;
    uint32_t w = u32(k, 36), h = u32(k, 40), faces = u32(k, 52), mips = u32(k, 56), extra = u32(k, 60);
    if (u32(k, 28) != kEtc1 || w != h || w < 4 || w > 8192 || w & (w - 1) || faces != 1 || extra > 4096 || k.size() < 64 + extra) return false;
    uint32_t full = 0;
    while (w >> full) full++;
    if (mips < 1 || mips > full) return false;
    out.size = int(w);
    out.mips = int(mips);
    out.glFormat = kEtc1;
    out.header = k.substr(0, 64 + extra);
    return true;
}

std::string encodeKtx(const Image &image, const SkyFormat &f) {
    std::string out = f.header;
    Image im = image;
    for (int m = 0; m < f.mips; m++) {
        int n = std::max(1, (im.w + 3) / 4);
        uint32_t bytes = uint32_t(n * n * 8);
        out.append(reinterpret_cast<const char *>(&bytes), 4);
        size_t at = out.size();
        out.resize(at + bytes);
        for (int by = 0; by < n; by++)
            for (int bx = 0; bx < n; bx++) {
                uint8_t p[16][3];
                for (int i = 0; i < 16; i++) {
                    int x = std::min(im.w - 1, bx * 4 + i % 4), y = std::min(im.h - 1, by * 4 + i / 4);
                    std::memcpy(p[i], &im.rgb[size_t(y * im.w + x) * 3], 3);
                }
                encodeBlock(p, reinterpret_cast<uint8_t *>(&out[at + size_t(by * n + bx) * 8]));
            }
        if (im.w > 1) im = resize(im, im.w / 2, im.h / 2);
    }
    return out;
}

bool decodeKtx(const std::string &k, Image &out) {
    SkyFormat f;
    if (!readFormat(k, f)) return false;
    int n = (f.size + 3) / 4;
    size_t at = f.header.size() + 4;
    if (k.size() < at + size_t(n) * size_t(n) * 8) return false;
    out = {f.size, f.size, std::vector<uint8_t>(size_t(f.size) * size_t(f.size) * 3)};
    for (int by = 0; by < n; by++)
        for (int bx = 0; bx < n; bx++) {
            uint8_t p[16][3];
            decodeBlock(reinterpret_cast<const uint8_t *>(&k[at + size_t(by * n + bx) * 8]), p);
            for (int i = 0; i < 16; i++)
                std::memcpy(&out.rgb[size_t((by * 4 + i / 4) * f.size + bx * 4 + i % 4) * 3], p[i], 3);
        }
    return true;
}

bool loadImage(const std::string &bytes, Image &out, int most, bool keepAlpha) {
    if (bytes.size() > size_t(std::numeric_limits<int>::max())) return false;
    int w, h, n;
    // Look at the size before unpacking: a small file can hold a huge picture.
    if (!stbi_info_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()), int(bytes.size()), &w, &h, &n)) return false;
    if (w < 1 || h < 1 || w > most || h > most || int64_t(w) * h > 8192 * 4096) return false;
    // Leave room for 16-bit RGBA, pass filtering, and decoder scratch space.
    size_t rawBudget = size_t(w) * h * 12 + (1u << 20);
    size_t inputBudget = std::min(bytes.size(), size_t(64u << 20)) * 2;
    ImageAllocationLimit limit(std::max(rawBudget, inputBudget));
    const int channels = keepAlpha && (n == 2 || n == 4) ? 4 : 3;
    const auto px = std::unique_ptr<unsigned char, decltype(&stbi_image_free)>(
        stbi_load_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()), int(bytes.size()), &w, &h, &n, channels),
        stbi_image_free);
    if (!px) return false;
    const size_t count = size_t(w) * h;
    if (channels == 3) {
        out = {w, h, std::vector<uint8_t>(px.get(), px.get() + count * 3)};
    } else {
        out = {w, h, std::vector<uint8_t>(count * 3), std::vector<uint8_t>(count)};
        for (size_t i = 0; i < count; ++i) {
            std::memcpy(&out.rgb[i * 3], px.get() + i * 4, 3);
            out.alpha[i] = px.get()[i * 4 + 3];
        }
    }
    return true;
}

Image resize(const Image &in, int w, int h) {
    if (in.w == w && in.h == h) return in;
    Image out{w, h, std::vector<uint8_t>(size_t(w) * size_t(h) * 3)};
    if (in.w < 1 || in.h < 1) return out;
    if (!in.alpha.empty()) out.alpha.resize(size_t(w) * h);
    double sx = double(in.w) / w, sy = double(in.h) / h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            // Shrinking: the average of the covered pixels. Growing: blend the four around.
            double sum[3] = {}, total = 0, visible = 0;
            double x0 = x * sx, x1 = x0 + sx, y0 = y * sy, y1 = y0 + sy;
            if (sx < 1) { x0 = (x + .5) * sx - .5; x1 = x0 + 1; }
            if (sy < 1) { y0 = (y + .5) * sy - .5; y1 = y0 + 1; }
            for (int j = int(std::floor(y0)); j < y1; j++)
                for (int i = int(std::floor(x0)); i < x1; i++) {
                    double a = (std::min(x1, i + 1.) - std::max(x0, double(i))) * (std::min(y1, j + 1.) - std::max(y0, double(j)));
                    if (a <= 0) continue;
                    const size_t source = size_t(std::clamp(j, 0, in.h - 1)) * in.w + std::clamp(i, 0, in.w - 1);
                    total += a;
                    // Transparent pixels contribute less colour when filtering.
                    if (!in.alpha.empty()) a *= in.alpha[source] / 255.;
                    visible += a;
                    for (int c = 0; c < 3; c++) sum[c] += a * in.rgb[source * 3 + c];
                }
            const size_t target = size_t(y) * w + x;
            if (visible > 0)
                for (int c = 0; c < 3; c++) out.rgb[target * 3 + c] = uint8_t(sum[c] / visible + .5);
            if (!out.alpha.empty()) out.alpha[target] = uint8_t(visible * 255 / total + .5);
        }
    return out;
}
