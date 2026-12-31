#include "sky.h"

#include "json.hpp"
#include "zip.h"
#ifdef CHABLIS_PRIVATE
#include "privategate.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <thread>

using nlohmann::json;

const std::array<const char *, 6> kFaces = {"ft", "bk", "lf", "rt", "up", "dn"};

namespace {
const char *kFolder = "android/textures/sky";
std::string faceFile(int i) { return std::string("sky512_") + kFaces[size_t(i)] + ".tex"; }
fs::path stateFile(const Paths &p) { return p.data / "sky-applied.json"; }

std::string apkMark(const Paths &p) {
    std::error_code ec;
    auto size = fs::file_size(p.apk, ec);
    if (ec) return "";
    return std::to_string(size) + "-" + std::to_string(fs::last_write_time(p.apk, ec).time_since_epoch().count());
}

bool applied(const Paths &p) {
    std::error_code ec;
    for (int i = 0; i < 6; i++)
        if (!fs::exists(p.overlay / kFolder / faceFile(i), ec)) return false;
    return true;
}

std::vector<fs::path> assetFolders() {
    std::vector<fs::path> out;
    if (const char *dir = std::getenv("CHABLIS_ASSETS")) out.push_back(dir);
    std::error_code ec;
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) { out.push_back(exe.parent_path() / "assets"); out.push_back(exe.parent_path().parent_path() / "share/catberry-chablis"); }
    out.push_back(CHABLIS_SHARE);
    return out;
}
const std::pair<const char *, const char *> kSkies[] = {
    {"vineyard-sunset", "Vineyard Sunset"}, {"morning-mist", "Morning Mist"}, {"harvest-moon", "Harvest Moon"},
    {"northern-lights", "Northern Lights"}, {"clear-day", "Clear Day"},
    {"poly-haven-sunrise", "Mountain Sunrise"}, {"poly-haven-clouds", "Partly Cloudy"},
    {"sunflowers-pure-sky", "Sunflowers (Pure Sky)"}, {"kloppenheim-02-pure-sky", "Kloppenheim 02 (Pure Sky)"}};

fs::path kept(const Paths &p) { return p.backups() / "sky"; }
bool ours(const Paths &p) { std::error_code ec; return fs::exists(stateFile(p), ec); }

// The folder or picture a sky is made from; empty if there is none.
fs::path sourceOf(const std::string &sky) {
#ifdef CHABLIS_PRIVATE
    if (const auto *entry = findPrivateSky(sky)) return privateSkyFolder(*entry);
#endif
    if (sky.rfind("folder:", 0) == 0) return sky.substr(7);
    if (sky.rfind("image:", 0) == 0) return sky.substr(6);
    if (sky.rfind("builtin:", 0) == 0)
        for (auto &b : builtinSkies()) if (b.id == sky.substr(8)) return b.folder;
    return {};
}

// Changes when any of the sky's pictures do.
std::string sourceMark(const std::string &sky) {
    std::error_code ec;
    fs::path from = sourceOf(sky);
    std::vector<std::string> parts;
    auto add = [&](const fs::path &f) {
        parts.push_back(std::to_string(fs::file_size(f, ec)) + "-" + std::to_string(fs::last_write_time(f, ec).time_since_epoch().count()));
    };
    if (from.empty()) return "";
    if (!fs::is_directory(from, ec)) add(from);
    else for (auto &e : fs::directory_iterator(from, ec)) if (e.is_regular_file(ec)) add(e.path());
    std::sort(parts.begin(), parts.end());
    std::string out;
    for (auto &x : parts) out += x + " ";
    return out;
}

std::string safeDump(const json &j) { return j.dump(-1, ' ', false, json::error_handler_t::replace) + "\n"; }
json stateOf(const std::string &sky, const std::string &apk) { return {{"sky", sky}, {"apk", apk}, {"source", sourceMark(sky)}}; }
} // namespace

#ifdef CHABLIS_PRIVATE
const std::array<PrivateSky, 3> kPrivateSkies = {{
    {"private:66mods-world-cup", "World Cup Stadium", "66mods-world-cup/stadium"},
    {"private:66mods-magic-redux-crystal", "Magic Redux Crystal", "66mods-magic-redux/crystal"},
    {"private:66mods-rivals-noir", "Rivals Noir", "66mods-rivals-noir/noir"},
}};

const PrivateSky *findPrivateSky(const std::string &id) {
    for (const auto &sky : kPrivateSkies)
        if (id == sky.id) return &sky;
    return nullptr;
}

fs::path privateAssetFolder() {
    std::error_code ec;
    const auto exe = fs::read_symlink("/proc/self/exe", ec);
    if (ec) return {};
    return exe.parent_path() / "private-assets";
}

fs::path privateSkyFolder(const PrivateSky &sky) {
    const auto root = privateAssetFolder();
    return root.empty() ? fs::path{} : root / sky.folder;
}
#endif

fs::path assetFile(const std::string &name) {
    std::error_code ec;
    for (auto &dir : assetFolders()) if (fs::exists(dir / name, ec)) return dir / name;
    return {};
}

bool knownSky(const std::string &id) {
    for (auto &k : kSkies) if (id == k.first) return true;
    return false;
}

std::vector<BuiltinSky> builtinSkies() {
    std::vector<BuiltinSky> out;
    std::error_code ec;
    for (auto &[id, title] : kSkies)
        for (auto &dir : assetFolders())
            if (fs::is_directory(dir / "skies" / id, ec)) { out.push_back({id, title, dir / "skies" / id}); break; }
    return out;
}

Image faceFromPanorama(const Image &pano, int face, int size) {
    // Facing direction, right and up of each face, as in Roblox's own files.
    static const int kDir[6][3][3] = {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
                                      {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
                                      {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},  {{0, -1, 0}, {0, 0, 1}, {-1, 0, 0}}};
    const double pi = 3.14159265358979323846;
    Image out{size, size, std::vector<uint8_t>(size_t(size) * size_t(size) * 3)};
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            double a = (2 * x + 1.) / size - 1, b = 1 - (2 * y + 1.) / size, d[3];
            for (int j = 0; j < 3; j++) d[j] = kDir[face][0][j] + a * kDir[face][1][j] + b * kDir[face][2][j];
            double u = (std::atan2(d[0], d[2]) / (2 * pi) + .5) * pano.w - .5;
            double v = (.5 - std::atan2(d[1], std::hypot(d[0], d[2])) / pi) * pano.h - .5;
            int iu = int(std::floor(u)), iv = int(std::floor(v));
            double fu = u - iu, fv = v - iv;
            for (int c = 0; c < 3; c++) {
                auto at = [&](int i, int j) {
                    i = (i % pano.w + pano.w) % pano.w;
                    return double(pano.rgb[size_t(std::clamp(j, 0, pano.h - 1) * pano.w + i) * 3 + size_t(c)]);
                };
                double top = at(iu, iv) * (1 - fu) + at(iu + 1, iv) * fu, low = at(iu, iv + 1) * (1 - fu) + at(iu + 1, iv + 1) * fu;
                out.rgb[size_t(y * size + x) * 3 + size_t(c)] = uint8_t(top * (1 - fv) + low * fv + .5);
            }
        }
    return out;
}

bool skyFaceFiles(const fs::path &source, std::array<fs::path, 6> &files, std::string &message) {
    std::error_code ec;
    for (size_t i = 0; i < kFaces.size(); i++) {
        // "sky_ft.png", "SkyboxFt.jpg", "ft.png": the name ends with the face.
        fs::path found;
        for (fs::directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
            const auto &e = *it;
            if (!e.is_regular_file(ec)) continue;
            std::string stem = e.path().stem().string(), ext = e.path().extension().string();
            for (auto *s : {&stem, &ext}) std::transform(s->begin(), s->end(), s->begin(), [](unsigned char c) { return char(std::tolower(c)); });
            bool picture = ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".ppm" || ext == ".img";
            if (picture && stem.size() >= 2 && stem.compare(stem.size() - 2, 2, kFaces[i]) == 0) {
                if (!found.empty()) {
                    message = std::string("The sky folder has more than one picture for face ") + kFaces[i] + ".";
                    return false;
                }
                found = e.path();
            }
        }
        if (ec) {
            message = "Couldn't read the sky folder.";
            return false;
        }
        if (found.empty()) {
            message = std::string("The sky folder has no picture ending in \"") + kFaces[size_t(i)] + "\". It needs six: ft, bk, lf, rt, up and dn.";
            return false;
        }
        files[i] = found;
    }
    return true;
}

bool loadFaces(const fs::path &source, std::array<Image, 6> &faces, std::string &message) {
    std::error_code ec;
    std::string bytes;
    if (!fs::is_directory(source, ec)) {
        Image pano;
        if (!readFile(source, bytes, 100u << 20) || !loadImage(bytes, pano)) {
            message = "Couldn't open " + source.filename().string() + " as a picture. Use a PNG or JPG, at most 8192 pixels wide.";
            return false;
        }
        int size = std::clamp(pano.w / 4, 256, 2048);
        for (int i = 0; i < 6; i++) faces[size_t(i)] = faceFromPanorama(pano, i, size);
        return true;
    }
    std::array<fs::path, 6> files;
    if (!skyFaceFiles(source, files, message)) return false;
    for (size_t i = 0; i < files.size(); i++) {
        const auto &found = files[i];
        if (!readFile(found, bytes, 100u << 20) || !loadImage(bytes, faces[size_t(i)], 4096)) {
            message = "Couldn't open " + found.filename().string() + " as a picture. Use PNG or JPG, at most 4096 pixels wide.";
            return false;
        }
    }
    return true;
}

bool removeSky(const Paths &p) {
    std::error_code ec;
    auto status = fs::symlink_status(stateFile(p), ec);
    if (status.type() == fs::file_type::not_found) return true;
    if (ec || !fs::is_regular_file(status)) return false;
    bool ok = true;
    for (int i = 0; i < 6; i++) {
        fs::path face = p.overlay / kFolder / faceFile(i), old = kept(p) / faceFile(i);
        std::string bytes;
        bool hadOriginal = fs::exists(old, ec);
        if (ec) {
            ok = false;
        } else if (hadOriginal) {
            if (!readFile(old, bytes) || !writeFile(face, bytes)) ok = false;
        } else {
            if (!removeRegularFile(face)) ok = false;
        }
    }
    // Keep every original until recovery is complete. A retry must be able to
    // distinguish an already restored original from a face it should remove.
    if (!ok || !removeRegularFile(stateFile(p))) return false;
    for (int i = 0; i < 6; i++) fs::remove(kept(p) / faceFile(i), ec);
    fs::remove(kept(p), ec);  // only if it is empty
    for (fs::path dir : {p.overlay / kFolder, p.overlay / "android/textures", p.overlay / "android"})
        if (fs::is_empty(dir, ec) && !ec) fs::remove(dir, ec);
    return true;
}

bool skyOutdated(const Paths &p, const std::string &sky) {
    if (sky.empty()) return ours(p);
#ifdef CHABLIS_PRIVATE
    if (findPrivateSky(sky) && !privateUnlocked(p)) return true;
#endif
    std::string text;
    if (!applied(p) || !readFile(stateFile(p), text)) return true;
    return text != safeDump(stateOf(sky, apkMark(p)));
}

SkyResult applySky(const Paths &p, const std::string &sky, std::string &message) {
    message.clear();
#ifdef CHABLIS_PRIVATE
    if (findPrivateSky(sky) && !privateUnlocked(p)) {
        if (!removeSky(p)) {
            message = "Couldn't restore the sky after private access was locked.";
            return SkyResult::Failed;
        }
        message = "Unlock the Private page to use the selected 66 Mods sky.";
        return SkyResult::BadImage;
    }
#endif
    if (sky.empty()) {
        if (!removeSky(p)) {
            message = "Couldn't put back the sky that was there before Chablis.";
            return SkyResult::Failed;
        }
        return SkyResult::Applied;
    }
    fs::path source = sourceOf(sky);
    if (source.empty()) {
        message = "This Chablis doesn't have that sky.";
        return SkyResult::BadImage;
    }

    Zip apk(p.apk);
    if (!apk.ok()) {
        message = "Couldn't find Roblox. Open Sober once so it can download it, then try again.";
        return SkyResult::Failed;
    }
    std::array<SkyFormat, 6> formats;
    for (int i = 0; i < 6; i++) {
        std::string original;
        if (apk.read("assets/" + std::string(kFolder) + "/" + faceFile(i), original) && readFormat(original, formats[size_t(i)])) continue;
        removeSky(p);
        message = "Roblox changed how it stores its sky, so Chablis took its custom sky out. A Chablis update is needed.";
        return SkyResult::UnknownFormat;
    }
    std::array<Image, 6> faces;
    if (!loadFaces(source, faces, message)) return SkyResult::BadImage;

    std::array<std::string, 6> encoded;
    std::vector<std::thread> work;
    for (size_t i = 0; i < 6; i++)
        work.emplace_back([&, i] { encoded[i] = encodeKtx(resize(faces[i], formats[i].size, formats[i].size), formats[i]); });
    for (auto &t : work) t.join();
    // Keep a sky mod that was there before Chablis, then mark the folder as ours
    // before the first face is written, so a crash halfway can still be undone.
    bool ready = true;
    if (!ours(p))
        for (int i = 0; i < 6; i++) {
            std::error_code ec;
            fs::remove(kept(p) / faceFile(i), ec);
            ready = ready && backupOnce(p.overlay / kFolder / faceFile(i), kept(p));
        }
    if (!ready || !writeFile(stateFile(p), safeDump(stateOf(sky, "")))) {
        message = "Couldn't write to " + p.data.string();
        return SkyResult::Failed;
    }
    for (int i = 0; i < 6; i++)
        if (!writeFile(p.overlay / kFolder / faceFile(i), encoded[size_t(i)])) {
            removeSky(p);
            message = "Couldn't write to Sober's mod folder: " + p.overlay.string();
            return SkyResult::Failed;
        }
    writeFile(stateFile(p), safeDump(stateOf(sky, apkMark(p))));
    return SkyResult::Applied;
}
