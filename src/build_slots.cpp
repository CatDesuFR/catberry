#include "build_slots.h"

#include "launch.h"
#include "safejson.h"

#include <algorithm>
#include <fstream>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace {
constexpr std::string_view kMagic = "CHABLIS-BUILD-1\n";
// Generous bound on the JSON header line, which now carries the whole config
// (FastFlags included). Large enough that realistic flag sets read back fine;
// saveBuild/renameBuild refuse to write a header past it rather than silently
// produce a file that can't be listed or read.
constexpr size_t kHeaderLimit = 1u << 20;

fs::path buildsDir(const Paths &p) { return p.data / "builds"; }

// Ids are exactly 12 lowercase hex chars so a build file name can never escape
// the builds folder.
bool validId(const std::string &id) {
    return id.size() == 12 && std::all_of(id.begin(), id.end(), [](unsigned char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

std::string genId() {
    static const char hex[] = "0123456789abcdef";
    std::random_device rd;
    std::string id(12, '0');
    for (auto &c : id) c = hex[rd() & 0xF];
    return id;
}

fs::path buildPath(const Paths &paths, const std::string &id) {
    if (!validId(id)) return {};
    return buildsDir(paths) / (id + ".build");
}

bool printable(const std::string &s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char ch) { return ch >= 32 && ch != 127; });
}

bool validBuild(const BuildSlot &build) {
    return !build.name.empty() && build.name.size() <= 80 &&
        build.name.find_first_not_of(' ') != std::string::npos && printable(build.name) &&
        build.sound.size() <= 300 && printable(build.sound) &&
        build.game.size() <= 64 && printable(build.game) &&
        build.placeId.size() <= 20 &&
        std::all_of(build.placeId.begin(), build.placeId.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
}

bool parseHeader(const std::string &line, BuildSlot &build) {
    auto fields = parseUntrusted(line);
    if (!fields.is_object() || !fields.contains("name") || !fields["name"].is_string() ||
        !fields.contains("sound") || !fields["sound"].is_string() ||
        !fields.contains("place") || !fields["place"].is_string()) return false;
    build.name = fields["name"].get<std::string>();
    build.sound = fields["sound"].get<std::string>();
    build.placeId = fields["place"].get<std::string>();
    build.game = (fields.contains("game") && fields["game"].is_string()) ? fields["game"].get<std::string>() : "";
    build.config = settingsFromJson(fields.contains("config") ? fields["config"] : nlohmann::json::object());
    return validBuild(build);
}

// Reads just the header (name/game); the embedded preset can be large.
bool readMeta(const fs::path &file, BuildSlot &meta) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(file, ec))) return false;
    std::ifstream input(file, std::ios::binary);
    std::string magicLine, header;  // read dynamically: the header line can be large
    return std::getline(input, magicLine) && magicLine + "\n" == kMagic &&
           std::getline(input, header) && header.size() <= kHeaderLimit && parseHeader(header, meta);
}

// Rename any readable legacy slot-*.build to a fresh id file. Corrupt legacy
// files are left in place and ignored.
void migrateLegacy(const Paths &paths) {
    std::error_code ec;
    const auto dir = buildsDir(paths);
    if (!fs::is_directory(fs::symlink_status(dir, ec))) return;
    std::vector<fs::path> legacy;
    for (const auto &entry : fs::directory_iterator(dir, ec)) {
        const auto name = entry.path().filename().string();
        if (name.rfind("slot-", 0) == 0 && entry.path().extension() == ".build") legacy.push_back(entry.path());
    }
    std::sort(legacy.begin(), legacy.end());
    for (const auto &old : legacy) {
        BuildSlot meta;
        if (!readMeta(old, meta)) continue;
        fs::path dest;
        do { dest = buildPath(paths, genId()); } while (fs::exists(dest));
        fs::rename(old, dest, ec);
    }
}

int buildCount(const Paths &paths) {
    std::error_code ec;
    const auto dir = buildsDir(paths);
    int n = 0;
    if (!fs::is_directory(fs::symlink_status(dir, ec))) return 0;
    for (const auto &entry : fs::directory_iterator(dir, ec))
        if (entry.path().extension() == ".build" && validId(entry.path().stem().string())) ++n;
    return n;
}
} // namespace

std::vector<BuildMeta> listBuilds(const Paths &paths) {
    migrateLegacy(paths);
    std::vector<fs::path> files;
    std::error_code ec;
    const auto dir = buildsDir(paths);
    if (fs::is_directory(fs::symlink_status(dir, ec)))
        for (const auto &entry : fs::directory_iterator(dir, ec)) {
            if (entry.path().extension() != ".build" || !validId(entry.path().stem().string())) continue;
            files.push_back(entry.path());
        }
    std::sort(files.begin(), files.end());   // by id: a stable order an edit never reshuffles
    std::vector<BuildMeta> out;
    for (const auto &file : files) {
        BuildSlot meta;
        if (readMeta(file, meta)) out.push_back({file.stem().string(), meta.name, meta.game, meta.config});
    }
    return out;
}

bool readBuild(const Paths &paths, const std::string &id, BuildSlot &build, std::string &error) {
    error.clear();
    const auto file = buildPath(paths, id);
    if (file.empty()) return false;
    std::error_code ec;
    auto status = fs::symlink_status(file, ec);
    if (status.type() == fs::file_type::not_found) return false;
    std::string bytes;
    error = "Couldn't read the saved build.";
    if (!fs::is_regular_file(status) || !readFile(file, bytes, (96u << 20) + kHeaderLimit) ||
        bytes.compare(0, kMagic.size(), kMagic) != 0) return false;
    const auto end = bytes.find('\n', kMagic.size());
    BuildSlot next;
    if (end == std::string::npos || end >= kHeaderLimit ||
        !parseHeader(bytes.substr(kMagic.size(), end - kMagic.size()), next)) return false;
    if (!next.look.decode(std::string_view(bytes).substr(end + 1), error, true)) return false;
    build = std::move(next);
    error.clear();
    return true;
}

bool saveBuild(const Paths &paths, std::string &id, const BuildSlot &build,
               const std::string &sky, std::string &error) {
    if (!validBuild(build)) {
        error = "Enter a build name with 1 to 80 bytes of text.";
        return false;
    }
    const bool creating = id.empty();
    if (!creating && !validId(id)) {
        error = "That build id isn't valid.";
        return false;
    }
    OverlayLock lock(paths, error);
    if (!lock) return false;
    std::error_code ec;
    fs::create_directories(buildsDir(paths), ec);
    if (creating) {
        if (buildCount(paths) >= kMaxBuilds) {
            error = "You can keep at most 100 builds. Delete one first.";
            return false;
        }
        do { id = genId(); } while (fs::exists(buildPath(paths, id)));
    }
    const auto file = buildPath(paths, id);
    std::string look;
    if (!UniversalPreset::capture(paths, sky, look, error, true)) return false;
    nlohmann::json fields = {{"name", build.name}, {"sound", build.sound},
                             {"place", build.placeId}, {"game", build.game},
                             {"config", settingsToJson(build.config)}};
    const std::string header = fields.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    if (header.size() > kHeaderLimit) {
        error = "This setup has too many FastFlags to save. Remove some and try again.";
        return false;
    }
    if (writeFile(file, std::string(kMagic) + header + "\n" + look)) return true;
    error = "Couldn't save the build.";
    return false;
}

bool deleteBuild(const Paths &paths, const std::string &id, std::string &error) {
    error.clear();
    const auto file = buildPath(paths, id);
    if (file.empty()) {
        error = "That build id isn't valid.";
        return false;
    }
    std::error_code ec;
    if (fs::remove(file, ec)) return true;
    error = ec ? "Couldn't delete the build." : "";
    return false;
}

bool renameBuild(const Paths &paths, const std::string &id, const std::string &name, std::string &error) {
    error.clear();
    const auto file = buildPath(paths, id);
    if (file.empty()) {
        error = "That build id isn't valid.";
        return false;
    }
    std::error_code ec;
    if (fs::symlink_status(file, ec).type() == fs::file_type::not_found) return false;  // missing: empty error
    std::string bytes;
    error = "Couldn't read the saved build.";
    if (!readFile(file, bytes, (96u << 20) + kHeaderLimit) || bytes.compare(0, kMagic.size(), kMagic) != 0) return false;
    const auto end = bytes.find('\n', kMagic.size());
    BuildSlot meta;
    if (end == std::string::npos || end >= kHeaderLimit ||
        !parseHeader(bytes.substr(kMagic.size(), end - kMagic.size()), meta)) return false;
    meta.name = name;
    if (!validBuild(meta)) {
        error = "Enter a build name with 1 to 80 bytes of text.";
        return false;
    }
    OverlayLock lock(paths, error);
    if (!lock) return false;
    nlohmann::json fields = {{"name", meta.name}, {"sound", meta.sound}, {"place", meta.placeId},
                             {"game", meta.game}, {"config", settingsToJson(meta.config)}};
    const std::string header = fields.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    if (header.size() > kHeaderLimit) {
        error = "This setup has too many FastFlags to save. Remove some and try again.";
        return false;
    }
    if (writeFile(file, std::string(kMagic) + header + "\n" + bytes.substr(end + 1))) { error.clear(); return true; }
    error = "Couldn't save the build.";
    return false;
}
