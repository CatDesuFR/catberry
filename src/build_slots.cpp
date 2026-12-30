#include "build_slots.h"

#include "launch.h"
#include "safejson.h"

#include <algorithm>
#include <fstream>
#include <cerrno>
#include <sys/stat.h>
#include <string_view>

namespace {
constexpr std::string_view kMagic = "CHABLIS-BUILD-1\n";
constexpr size_t kHeaderLimit = 4096;

fs::path slotPath(const Paths &paths, int slot) {
    if (slot < 0 || slot >= kBuildSlots) return {};
    return paths.data / "builds" / ("slot-" + std::to_string(slot + 1) + ".build");
}

bool validBuild(const BuildSlot &build) {
    auto plain = [](unsigned char ch) { return ch >= 32 && ch != 127; };
    return !build.name.empty() && build.name.size() <= 80 &&
        build.name.find_first_not_of(' ') != std::string::npos &&
        std::all_of(build.name.begin(), build.name.end(), plain) &&
        build.sound.size() <= 300 && build.placeId.size() <= 20 &&
        std::all_of(build.sound.begin(), build.sound.end(), plain) &&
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
    return validBuild(build);
}
} // namespace

std::string buildSlotName(const Paths &paths, int slot) {
    const auto file = slotPath(paths, slot);
    // Look at the metadata only. The embedded preset can be large.
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(file, ec))) return {};
    std::ifstream input(file, std::ios::binary);
    char header[kHeaderLimit] = {};
    BuildSlot build;
    if (input.getline(header, sizeof header) && std::string(header) + "\n" == kMagic &&
        input.getline(header, sizeof header) && parseHeader(header, build)) return build.name;
    return {};
}

bool readBuildSlot(const Paths &paths, int slot, BuildSlot &build, std::string &error) {
    error.clear();
    const auto file = slotPath(paths, slot);
    std::error_code ec;
    auto status = fs::symlink_status(file, ec);
    if (status.type() == fs::file_type::not_found) return false;
    std::string bytes;
    error = "Couldn't read the saved build.";
    if (!fs::is_regular_file(status) || !readFile(file, bytes, (96u << 20) + kHeaderLimit) ||
        bytes.compare(0, kMagic.size(), kMagic) != 0) return false;
    const auto end = bytes.find('\n', kMagic.size());
    BuildSlot next;
    if (end >= kHeaderLimit || !parseHeader(bytes.substr(kMagic.size(), end - kMagic.size()), next)) return false;
    if (!next.look.decode(std::string_view(bytes).substr(end + 1), error, true)) return false;
    build = std::move(next);
    return true;
}

bool saveBuildSlot(const Paths &paths, int slot, const BuildSlot &build,
                   const std::string &sky, std::string &error) {
    const auto file = slotPath(paths, slot);
    if (file.empty() || !validBuild(build)) {
        error = "Enter a build name with 1 to 80 bytes of text.";
        return false;
    }
    OverlayLock lock(paths, error);
    if (!lock) return false;
    const auto folder = file.parent_path();
    std::error_code ec;
    if ((mkdir(folder.c_str(), 0700) != 0 && errno != EEXIST) ||
        !fs::is_directory(fs::symlink_status(folder, ec))) {
        error = "Couldn't create the local build folder.";
        return false;
    }
    std::string look;
    if (!UniversalPreset::capture(paths, sky, look, error, true)) return false;
    nlohmann::json fields = {{"name", build.name}, {"sound", build.sound}, {"place", build.placeId}};
    std::string bytes = std::string(kMagic) + fields.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
    bytes += look;
    if (writeFile(file, bytes)) return true;
    error = "Couldn't save the build slot.";
    return false;
}
