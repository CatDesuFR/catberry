#include "store.h"

#include <atomic>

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

json Store::readUnlocked(const std::string &name) const {
    fs::path file = fs::path(paths_.data) / name;
    std::ifstream in(file);
    if (!in) return json::object();
    json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        in.close();
        std::error_code ec;
        fs::rename(file, fs::path(file.string() + ".bad"), ec);
        return json::object();
    }
    return j;
}

void Store::writeUnlocked(const std::string &name, const json &j) {
    static std::atomic<unsigned> counter{0};
    fs::path dir(paths_.data);
    fs::create_directories(dir);
    fs::path tmp = dir / (name + "." + std::to_string(counter++) + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << j.dump(2);
        if (!out) throw std::runtime_error("can't write " + tmp.string());
    }
    fs::rename(tmp, dir / name);
}

json Store::readJson(const std::string &name) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return readUnlocked(name);
}

void Store::writeJson(const std::string &name, const json &j) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    writeUnlocked(name, j);
}

void Store::update(const std::string &name, const std::function<void(json &)> &change) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    json j = readUnlocked(name);
    change(j);
    writeUnlocked(name, j);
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
    update("edits.json", [&](json &j) { j[uri] = {{"title", e.title}, {"artist", e.artist}, {"cover", e.cover}}; });
}

void Store::resetEdit(const std::string &uri) {
    update("edits.json", [&](json &j) { j.erase(uri); });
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
