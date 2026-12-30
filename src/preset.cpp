#include "preset.h"

#include "assets.h"
#include "fetch.h"
#include "launch.h"
#include "settings.h"
#include "sky.h"
#ifdef CHABLIS_PRIVATE
#include "privategate.h"
#endif

#include <cerrno>
#include <cstdio>
#include <cstdint>
#include <fcntl.h>
#include <cstdlib>
#include <set>
#include <string_view>

namespace {
constexpr std::string_view kMagic = "CHABLIS-PRESET\n";
constexpr unsigned char kVersion = 1;
constexpr size_t kPresetLimit = 96u << 20;
constexpr size_t kImageLimit = 64u << 20;
constexpr size_t kIdLimit = 48;

class Reader {
public:
    explicit Reader(std::string_view bytes) : left_(bytes) {}
    int byte() {
        if (left_.empty()) return -1;
        auto value = static_cast<unsigned char>(left_.front());
        left_.remove_prefix(1);
        return value;
    }
    bool field(std::string &value, size_t limit) {
        if (left_.size() < 4) return false;
        uint32_t size = 0;
        for (int i = 0; i < 4; ++i) size = (size << 8) | uint32_t(byte());
        if (!size || size > limit || size > left_.size()) return false;
        value = left_.substr(0, size);
        left_.remove_prefix(size);
        return true;
    }
    bool empty() const { return left_.empty(); }

private:
    std::string_view left_;
};

bool addField(std::string &bytes, const std::string &value) {
    if (bytes.size() + 4 + value.size() > kPresetLimit) return false;
    for (int shift = 24; shift >= 0; shift -= 8)
        bytes += char((value.size() >> shift) & 255);
    bytes += value;
    return true;
}

bool validSkyPicture(const std::string &bytes, bool panorama) {
    Image image;
    return loadImage(bytes, image, panorama ? 8192 : 4096);
}

bool inside(const fs::path &file, const fs::path &directory) {
    std::error_code ec;
    auto root = fs::weakly_canonical(directory, ec);
    if (ec) return false;
    auto path = fs::canonical(file, ec);
    if (ec) return false;
    auto relative = path.lexically_relative(root);
    return !relative.empty() && *relative.begin() != "..";
}

std::string builtinTitle(const std::string &id) {
    for (const auto &sky : builtinSkies())
        if (sky.id == id) return sky.title;
    return {};
}

// Stage next to the chosen destination and publish the complete file without
// overwriting an existing file or following a link at the destination.
bool publishPreset(const fs::path &file, const std::string &bytes) {
    std::error_code ec;
    auto absolute = fs::absolute(file, ec);
    if (ec || absolute.filename().empty()) return false;
    TempDir temp(absolute.parent_path().string());
    if (temp.path().empty()) return false;
    fs::path staged = fs::path(temp.path()) / "preset";
    if (!writeFile(staged, bytes)) return false;
    if (renameat2(AT_FDCWD, staged.c_str(), AT_FDCWD, absolute.c_str(), RENAME_NOREPLACE) == 0) return true;
    if (errno != ENOSYS && errno != EINVAL && errno != EOPNOTSUPP) return false;
    fs::create_hard_link(staged, absolute, ec);
    return !ec;
}
} // namespace

bool UniversalPreset::read(const fs::path &file, std::string &error) {
    *this = UniversalPreset{};
    error.clear();
    std::string bytes;
    if (!readFile(file, bytes, kPresetLimit)) {
        error = "Couldn't read the preset. It must be a regular file up to 96 MiB.";
        return false;
    }
    return decode(bytes, error, false);
}

bool UniversalPreset::decode(std::string_view stream, std::string &error, bool local) {
    *this = UniversalPreset{};
    if (stream.size() > kPresetLimit) {
        error = "The look exceeds 96 MiB.";
        return false;
    }
    if (stream.substr(0, kMagic.size()) != kMagic) {
        error = "This isn't a Chablis Universal Preset.";
        return false;
    }
    Reader reader(stream.substr(kMagic.size()));
    if (reader.byte() != kVersion) {
        error = "This Chablis version can't open that preset version.";
        return false;
    }
    int kind = reader.byte();
    error = "The preset contains an invalid sky or picture.";
    if (kind < int(Sky::Default) || kind > int(local ? Sky::Private : Sky::Faces)) return false;
    sky_ = static_cast<Sky>(kind);
    if (sky_ == Sky::Builtin) {
        if (!reader.field(builtin_, kIdLimit) || !knownSky(builtin_)) return false;
        if (builtinTitle(builtin_).empty()) {
            error = "This installation is missing the preset's built-in sky.";
            return false;
        }
    }
    if (sky_ == Sky::Private) {
#ifdef CHABLIS_PRIVATE
        if (!reader.field(builtin_, kIdLimit) || !findPrivateSky(builtin_)) return false;
#else
        error = "This build uses a private sky. Open it in the private edition.";
        return false;
#endif
    }
    size_t pictureCount = sky_ == Sky::Panorama ? 1 : sky_ == Sky::Faces ? kFaces.size() : 0;
    for (size_t i = 0; i < pictureCount; ++i) {
        pictures_.emplace_back();
        if (!reader.field(pictures_.back(), kImageLimit) || !validSkyPicture(pictures_.back(), sky_ == Sky::Panorama)) return false;
    }
    int count = reader.byte();
    error = "The preset contains invalid, repeated, or unsupported texture slots.";
    if (count < 0 || size_t(count) > replaceableAssets().size()) return false;
    std::set<std::string> seen;
    for (int i = 0; i < count; ++i) {
        Texture texture;
        if (!reader.field(texture.id, kIdLimit) || !findAsset(texture.id) || !seen.insert(texture.id).second ||
            !reader.field(texture.bytes, kImageLimit) || !validTexture(texture.bytes)) return false;
        textures_.push_back(std::move(texture));
    }
    if (!reader.empty()) {
        error = "The preset contains unexpected trailing data.";
        return false;
    }
    error.clear();
    valid_ = true;
    return true;
}

std::string UniversalPreset::summary() const {
    if (!valid_) return {};
    std::string result = "Sky: ";
    switch (sky_) {
    case Sky::Default: result += "Roblox default"; break;
    case Sky::Builtin: result += builtinTitle(builtin_); break;
    case Sky::Panorama: result += "Custom panorama"; break;
    case Sky::Faces: result += "Custom six-face sky"; break;
    case Sky::Private:
#ifdef CHABLIS_PRIVATE
        result += findPrivateSky(builtin_)->title;
#endif
        break;
    }
    for (const auto &texture : textures_) result += "\nTexture: " + findAsset(texture.id)->title;
    return result;
}

bool UniversalPreset::apply(const Paths &paths, std::string &savedSky, std::string &message) const {
    if (blockedWhileRunning(message)) return false;
    OverlayLock lock(paths, message);
    if (!lock || blockedWhileRunning(message)) return false;
    return applyLocked(paths, savedSky, message, false, true);
}

bool UniversalPreset::applyBuild(const Paths &paths, std::string &sky, std::string &message, bool rememberSky) const {
    return applyLocked(paths, sky, message, true, rememberSky);
}

bool UniversalPreset::applyLocked(const Paths &paths, std::string &savedSky, std::string &message, bool build, bool rememberSky) const {
    if (!valid_ || (sky_ == Sky::Private && !build)) {
        message = "Open a valid preset first.";
        return false;
    }

    std::string sky;
#ifdef CHABLIS_PRIVATE
    if (sky_ == Sky::Private) {
        if (!privateUnlocked(paths)) {
            message = "Unlock the private edition to apply this build's sky.";
            return false;
        }
        sky = builtin_;
    }
#endif
    if (sky_ == Sky::Builtin) {
        if (builtinTitle(builtin_).empty()) {
            message = "The preset's built-in sky is missing.";
            return false;
        }
        sky = "builtin:" + builtin_;
    }

    // Imported sources live in a private, unique folder. Keep them if any
    // recovery record still points there after an incomplete rollback.
    fs::path installed;
    bool keepSources = false;
    if (!pictures_.empty() || !textures_.empty()) {
        auto parent = paths.data / "preset-assets";
        std::error_code ec;
        fs::create_directory(parent, ec);
        if (ec || !fs::is_directory(fs::symlink_status(parent, ec))) {
            message = "Couldn't create the managed preset folder.";
            return false;
        }
        // A unique name on the same filesystem as the managed directory.
        std::string pattern = (parent / "import-XXXXXX").string();
        if (!mkdtemp(pattern.data())) {
            message = "Couldn't create a managed copy of the preset pictures.";
            return false;
        }
        installed = pattern;
    }

    auto writePictures = [&] {
        for (size_t i = 0; i < pictures_.size(); ++i) {
            fs::path name = sky_ == Sky::Panorama ? "panorama.img" : std::string(kFaces[i]) + ".img";
            if (!writeFile(installed / "sky" / name, pictures_[i])) return false;
        }
        return true;
    };
    auto applyFiles = [&] {
        if (!writePictures()) {
            message = "Couldn't save the preset's sky pictures.";
            return false;
        }
        if (sky_ == Sky::Panorama) sky = "image:" + (installed / "sky/panorama.img").string();
        if (sky_ == Sky::Faces) sky = "folder:" + (installed / "sky").string();
        std::vector<AssetReplacement> replacements;
        for (const auto &texture : textures_) {
            fs::path source = installed / "textures" / (texture.id + ".png");
            if (!writeFile(source, texture.bytes)) {
                message = "Couldn't save the preset's texture pictures.";
                return false;
            }
            replacements.push_back({findAsset(texture.id)->apkPath, source.string()});
        }
        if (blockedWhileRunning(message)) return false;
        return replaceAssets(paths, replacements, [&](std::string &error) {
            return !rememberSky || setSavedSky(paths, sky, error);
        }, keepSources, message, build);
    };
    if (!applyFiles()) {
        std::error_code ec;
        if (!installed.empty() && !keepSources) fs::remove_all(installed, ec);
        return false;
    }
    savedSky = std::move(sky);
    if (!build) message = "Preset imported. It takes effect the next time you launch Roblox through Chablis.";
    return true;
}

bool UniversalPreset::capture(const Paths &paths, const std::string &sky, std::string &bytes,
                              std::string &error, bool local) {
#ifdef CHABLIS_PRIVATE
    const auto privateFolder = privateAssetFolder();
    const auto privatePicture = [&](const fs::path &picture) {
        return !privateFolder.empty() && inside(picture, privateFolder);
    };
    if (findPrivateSky(sky) && (!local || !privateUnlocked(paths))) {
        error = "Private pack assets can't be exported.";
        return false;
    }
#endif
    Sky kind = Sky::Default;
    std::string builtin;
    std::vector<fs::path> pictures;
#ifdef CHABLIS_PRIVATE
    if (findPrivateSky(sky)) {
        kind = Sky::Private;
        builtin = sky;
    } else
#endif
    if (sky.rfind("builtin:", 0) == 0) {
        kind = Sky::Builtin;
        builtin = sky.substr(8);
        if (builtinTitle(builtin).empty()) {
            error = "The selected built-in sky is missing.";
            return false;
        }
    } else if (sky.rfind("image:", 0) == 0) {
        kind = Sky::Panorama;
        pictures.emplace_back(sky.substr(6));
    } else if (sky.rfind("folder:", 0) == 0) {
        kind = Sky::Faces;
        std::array<fs::path, 6> faces;
        if (!skyFaceFiles(sky.substr(7), faces, error)) return false;
        pictures.assign(faces.begin(), faces.end());
    } else if (!sky.empty()) {
        error = "The selected sky can't be exported.";
        return false;
    }

    bytes = kMagic;
    bytes += char(kVersion);
    bytes += char(kind);
    if (kind == Sky::Builtin || kind == Sky::Private) addField(bytes, builtin);
    for (const auto &picture : pictures) {
#ifdef CHABLIS_PRIVATE
        if (privatePicture(picture)) {
            error = "Private pack assets can't be exported.";
            return false;
        }
#endif
        if (!local && inside(picture, paths.data / "skies")) {
            error = "Community gallery skies aren't available for preset export.";
            return false;
        }
        std::string image;
        if (!readFile(picture, image, kImageLimit) || !validSkyPicture(image, kind == Sky::Panorama)) {
            error = "Couldn't export a sky picture. Check that it opens and is at most 64 MiB.";
            return false;
        }
        if (!addField(bytes, image)) {
            error = "The preset would exceed 96 MiB.";
            return false;
        }
    }

    std::vector<AssetReplacement> current;
    if (!loadReplacements(paths, current, error)) return false;
#ifdef CHABLIS_PRIVATE
    for (const auto &replacement : current) {
        if (privatePicture(replacement.source)) {
            error = "Private pack assets can't be exported.";
            return false;
        }
    }
#endif
    std::vector<AssetTarget> targets;
    for (const auto &target : replaceableAssets())
        for (const auto &replacement : current)
            if (replacement.apkPath == target.apkPath) targets.push_back(target);
    bytes += char(targets.size());
    for (const auto &target : targets) {
        std::string image;
        if (!readFile(paths.overlay / target.apkPath, image, kImageLimit) || !validTexture(image)) {
            error = "Couldn't export the active replacement for " + target.title + ".";
            return false;
        }
        if (!addField(bytes, target.id) || !addField(bytes, image)) {
            error = "The preset would exceed 96 MiB.";
            return false;
        }
    }
    error.clear();
    return true;
}

bool exportPreset(const Paths &paths, const std::string &sky, const fs::path &file, std::string &error) {
    OverlayLock lock(paths, error);
    if (!lock) return false;
    std::string bytes;
    if (!UniversalPreset::capture(paths, sky, bytes, error, false)) return false;
    if (!publishPreset(file, bytes)) {
        error = "Couldn't save the preset. Pick a new filename in a writable folder.";
        return false;
    }
    error.clear();
    return true;
}
