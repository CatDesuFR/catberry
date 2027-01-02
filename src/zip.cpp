#include "zip.h"

#include "stb_image.h"

#include <array>
#include <climits>

namespace {
uint64_t le(const std::string &s, size_t i, int n) {
    uint64_t v = 0;
    for (int k = n - 1; k >= 0; k--) v = v << 8 | (unsigned char)s[i + size_t(k)];
    return v;
}
std::string le(uint64_t v, int n) {
    std::string s;
    for (int k = 0; k < n; k++) s.push_back(char(v >> (8 * k)));
    return s;
}
bool readAt(std::ifstream &in, uint64_t at, size_t n, std::string &out) {
    out.assign(n, '\0');
    in.clear();
    in.seekg(std::streamoff(at));
    in.read(out.data(), std::streamsize(n));
    return size_t(in.gcount()) == n;
}
} // namespace

uint32_t crc32(const void *data, size_t n, uint32_t before) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = ~before;
    auto p = static_cast<const unsigned char *>(data);
    while (n--) c = table[(c ^ *p++) & 255] ^ (c >> 8);
    return ~c;
}

Zip::Zip(const fs::path &file) : file_(file) {
    std::error_code ec;
    uint64_t size = fs::file_size(file, ec);
    if (ec || size < 22) return;
    std::ifstream in(file, std::ios::binary);
    size_t tail = size_t(std::min<uint64_t>(size, 65557));
    std::string buf, dir;
    if (!readAt(in, size - tail, tail, buf)) return;
    size_t end = buf.rfind(std::string("PK\5\6", 4), tail - 22);
    if (end == std::string::npos) return;
    size_t count = size_t(le(buf, end + 10, 2));
    uint64_t dirSize = le(buf, end + 12, 4), dirAt = le(buf, end + 16, 4);
    if (dirAt + dirSize > size || !readAt(in, dirAt, size_t(dirSize), dir)) return;
    for (size_t i = 0, n = 0; n < count; n++) {
        if (i + 46 > dir.size() || le(dir, i, 4) != 0x02014b50) return;
        size_t name = size_t(le(dir, i + 28, 2)), extra = size_t(le(dir, i + 30, 2)), note = size_t(le(dir, i + 32, 2));
        if (i + 46 + name > dir.size()) return;
        const bool unixMade = le(dir, i + 5, 1) == 3;
        const bool link = unixMade && (le(dir, i + 38, 4) >> 16 & 0170000) == 0120000;
        entries_.push_back({dir.substr(i + 46, name), le(dir, i + 42, 4), le(dir, i + 20, 4), le(dir, i + 24, 4),
                            uint32_t(le(dir, i + 16, 4)), uint16_t(le(dir, i + 10, 2)), link});
        i += 46 + name + extra + note;
    }
    ok_ = true;
}

const Zip::Entry *Zip::find(const std::string &name) const {
    for (auto &e : entries_) if (e.name == name) return &e;
    return nullptr;
}

bool Zip::read(const std::string &name, std::string &out, uint64_t limit) const {
    const Entry *e = find(name);
    return e && read(*e, out, limit);
}

bool Zip::read(const Entry &e, std::string &out, uint64_t limit) const {
    if (e.size > limit || e.packed > limit || e.size > INT_MAX || e.packed > INT_MAX) return false;
    std::ifstream in(file_, std::ios::binary);
    std::string head, data;
    if (!readAt(in, e.offset, 30, head) || le(head, 0, 4) != 0x04034b50) return false;
    std::error_code ec;
    const uint64_t at = e.offset + 30 + le(head, 26, 2) + le(head, 28, 2);
    if (at + e.packed > fs::file_size(file_, ec) || ec || !readAt(in, at, size_t(e.packed), data)) return false;
    if (e.method == 0) out = std::move(data);
    else if (e.method == 8) {
        out.assign(size_t(e.size), '\0');
        char none;
        if (stbi_zlib_decode_noheader_buffer(e.size ? out.data() : &none, int(e.size), data.data(), int(data.size())) != int(e.size)) return false;
    } else return false;
    return out.size() == e.size && crc32(out.data(), out.size()) == e.crc;
}

ZipOut::ZipOut(const fs::path &file) : file_(file) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    temp_ = hiddenName(file.parent_path(), "zip");
    out_.open(temp_, std::ios::binary | std::ios::trunc);
    if (!out_) throw Fail("Could not write to " + text(file.parent_path()) + ".");
}
ZipOut::~ZipOut() {
    if (done_) return;
    out_.close();
    std::error_code ec;
    fs::remove(temp_, ec);
}
void ZipOut::put(const std::string &data) {
    out_.write(data.data(), std::streamsize(data.size()));
    if (!out_) throw Fail("Could not write " + text(file_) + ". Is the disk full?");
    at_ += data.size();
}
void ZipOut::add(const std::string &name, const std::string &data) {
    if (at_ + data.size() > 0xFFFF0000ull || count_ == 0xFFFE) throw Fail("This is too large for one file.");
    const std::string crc = le(crc32(data.data(), data.size()), 4), size = le(data.size(), 4);
    // UTF-8 names, stored, 1980-01-01: the same content makes the same file.
    const std::string common = le(0x0800, 2) + le(0, 2) + le(0, 2) + le(0x21, 2) + crc + size + size + le(name.size(), 2);
    directory_ += std::string("PK\1\2", 4) + le(0x0314, 2) + le(20, 2) + common + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 2) +
                  le(uint64_t(name.back() == '/' ? 040755 : 0100644) << 16, 4) + le(at_, 4) + name;
    put(std::string("PK\3\4", 4) + le(20, 2) + common + le(0, 2) + name);
    put(data);
    count_++;
}
void ZipOut::addFolder(const std::string &name) { add(name + "/", ""); }
void ZipOut::finish() {
    const uint64_t from = at_;
    const std::string dir = directory_;
    put(dir);
    put(std::string("PK\5\6", 4) + le(0, 4) + le(count_, 2) + le(count_, 2) + le(dir.size(), 4) + le(from, 4) + le(0, 2));
    out_.close();
    if (!out_) throw Fail("Could not write " + text(file_) + ". Is the disk full?");
    replaceFile(temp_, file_);
    done_ = true;
}
