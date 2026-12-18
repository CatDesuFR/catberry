#include "store.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
using nlohmann::json;

uint64_t fnv1a64File(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("can't read " + path);
    uint64_t h = 1469598103934665603ull;
    char buf[65536];
    while (in.read(buf, sizeof buf) || in.gcount() > 0) {
        for (std::streamsize i = 0; i < in.gcount(); ++i) {
            h ^= static_cast<unsigned char>(buf[i]);
            h *= 1099511628211ull;
        }
        if (!in) break;
    }
    return h;
}

Store::Store(Paths p) : paths_(std::move(p)) {}

json Store::readJson(const std::string &name) const {
    std::ifstream in(fs::path(paths_.data) / name);
    if (!in) return json::object();
    json j = json::parse(in, nullptr, false);
    return j.is_discarded() || !j.is_object() ? json::object() : j;
}

void Store::writeJson(const std::string &name, const json &j) {
    fs::path dir(paths_.data);
    fs::create_directories(dir);
    fs::path tmp = dir / (name + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << j.dump(2);
        if (!out) throw std::runtime_error("can't write " + tmp.string());
    }
    fs::rename(tmp, dir / name);
}

std::map<std::string, Edit> Store::edits() const {
    std::map<std::string, Edit> out;
    json all = readJson("edits.json");
    for (auto &[uri, e] : all.items()) {
        if (!e.is_object()) continue;
        out[uri] = {e.value("title", ""), e.value("artist", ""), e.value("cover", "")};
    }
    return out;
}

void Store::setEdit(const std::string &uri, const Edit &e) {
    json j = readJson("edits.json");
    j[uri] = {{"title", e.title}, {"artist", e.artist}, {"cover", e.cover}};
    writeJson("edits.json", j);
}

void Store::resetEdit(const std::string &uri) {
    json j = readJson("edits.json");
    j.erase(uri);
    writeJson("edits.json", j);
}

namespace {
bool sameContent(const fs::path &a, const fs::path &b) {
    return fs::file_size(a) == fs::file_size(b) && fnv1a64File(a.string()) == fnv1a64File(b.string());
}
} // namespace

std::string Store::importFile(const std::string &src) {
    fs::path from(src), dir(paths_.music);
    fs::create_directories(dir);
    std::string stem = from.stem().string(), ext = from.extension().string();
    for (int n = 1;; ++n) {
        fs::path to = dir / (n == 1 ? stem + ext : stem + " (" + std::to_string(n) + ")" + ext);
        if (!fs::exists(to)) {
            fs::copy_file(from, to);
            return to.string();
        }
        if (sameContent(from, to)) return to.string();
    }
}

std::string Store::saveCover(const std::string &src) {
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(fnv1a64File(src)));
    std::string name = std::string(hex) + fs::path(src).extension().string();
    fs::path dir = fs::path(paths_.data) / "covers";
    fs::create_directories(dir);
    if (!fs::exists(dir / name)) fs::copy_file(src, dir / name);
    return "covers/" + name;
}
