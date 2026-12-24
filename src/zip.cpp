#include "zip.h"

#include "stb_image.h"

#include <cstdlib>
#include <cstring>
#include <fstream>

namespace {
uint32_t u32(const std::string &s, size_t i) { uint32_t v; std::memcpy(&v, s.data() + i, 4); return v; }
uint16_t u16(const std::string &s, size_t i) { uint16_t v; std::memcpy(&v, s.data() + i, 2); return v; }

bool readAt(std::ifstream &in, uint64_t at, size_t n, std::string &out) {
    out.assign(n, '\0');
    in.clear();
    in.seekg(std::streamoff(at));
    in.read(&out[0], std::streamsize(n));
    return size_t(in.gcount()) == n;
}
} // namespace

Zip::Zip(const fs::path &file) : file_(file) {
    std::error_code ec;
    uint64_t size = fs::file_size(file, ec);
    if (ec || size < 22) return;
    std::ifstream in(file, std::ios::binary);
    size_t tail = size_t(std::min<uint64_t>(size, 65557));
    std::string buf;
    if (!readAt(in, size - tail, tail, buf)) return;
    size_t end = std::string::npos;
    for (size_t i = tail - 22 + 1; i-- > 0;)
        if (u32(buf, i) == 0x06054b50) { end = i; break; }
    if (end == std::string::npos) return;
    size_t count = u16(buf, end + 10);
    uint32_t dirSize = u32(buf, end + 12), dirAt = u32(buf, end + 16);
    std::string dir;
    if (uint64_t(dirAt) + dirSize > size || !readAt(in, dirAt, dirSize, dir)) return;
    for (size_t i = 0, n = 0; n < count; n++) {
        if (i + 46 > dir.size() || u32(dir, i) != 0x02014b50) return;
        size_t name = u16(dir, i + 28), extra = u16(dir, i + 30), note = u16(dir, i + 32);
        if (i + 46 + name > dir.size()) return;
        entries_.push_back({dir.substr(i + 46, name), u32(dir, i + 42), u32(dir, i + 20), u32(dir, i + 24), u16(dir, i + 10)});
        i += 46 + name + extra + note;
    }
    ok_ = true;
}

std::vector<std::string> Zip::names() const {
    std::vector<std::string> out;
    for (auto &e : entries_) out.push_back(e.name);
    return out;
}

bool Zip::read(const std::string &name, std::string &out, size_t limit) const {
    for (auto &e : entries_) {
        if (e.name != name) continue;
        if (e.size > limit || e.packed > limit) return false;
        std::ifstream in(file_, std::ios::binary);
        std::string head, data;
        if (!readAt(in, e.offset, 30, head) || u32(head, 0) != 0x04034b50) return false;
        if (!readAt(in, uint64_t(e.offset) + 30 + u16(head, 26) + u16(head, 28), e.packed, data)) return false;
        if (e.method == 0) { out = data; return e.packed == e.size; }
        if (e.method != 8) return false;
        out.assign(e.size, '\0');
        return stbi_zlib_decode_noheader_buffer(&out[0], int(out.size()), data.data(), int(data.size())) == int(e.size);
    }
    return false;
}
