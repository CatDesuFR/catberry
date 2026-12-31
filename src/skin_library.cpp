#include "skin_library.h"

#include "json.hpp"
#include "launch.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace skin {
namespace {
using nlohmann::json;

constexpr int maxTextureSide = 1536;
constexpr size_t maxLibraryBytes = 1u << 20;
constexpr size_t maxPathBytes = 4096;

bool validName(const std::string &name) {
    return name.size() <= 80 && name.find_first_not_of(' ') != std::string::npos &&
           name.find("##") == std::string::npos &&
           std::none_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32 || ch == 127; });
}

bool validPath(const fs::path &path) {
    return path.is_absolute() && path.native().size() <= maxPathBytes &&
           path.native().find('\0') == std::string::npos;
}

fs::path libraryFile(const Paths &paths) { return paths.data / "skin-library.json"; }

bool savePreviews(const Paths &paths, const std::vector<Preview> &entries, std::string &error) {
    json data = json::array();
    for (const auto &entry : entries)
        data.push_back({{"name", entry.name}, {"model", entry.model.string()}, {"texture", entry.texture.string()}});
    try {
        const auto bytes = data.dump(2) + "\n";
        if (bytes.size() <= maxLibraryBytes && writeFile(libraryFile(paths), bytes)) return true;
    } catch (const json::type_error &) {
        error = "Preview names and paths must be valid UTF-8.";
        return false;
    }
    error = "Couldn't write the saved preview list.";
    return false;
}

bool bundleFile(const fs::path &file) {
    std::error_code ec;
    return fs::is_directory(fs::symlink_status(file.parent_path(), ec)) &&
           fs::is_regular_file(fs::symlink_status(file, ec));
}
} // namespace

bool readTexture(const fs::path &file, Image &image, std::string &error) {
    std::string bytes;
    if (!readFile(file, bytes, 60u << 20) ||
        (bytes.compare(0, 8, "\x89PNG\r\n\x1a\n") != 0 && bytes.compare(0, 3, "\xff\xd8\xff") != 0) ||
        !loadImage(bytes, image, 4096)) {
        error = "Choose a readable PNG or JPEG up to 60 MiB and 4096 pixels per side.";
        return false;
    }
    const double scale = double(maxTextureSide) / std::max(image.w, image.h);
    if (scale < 1)
        image = resize(image, std::max(1, int(std::round(image.w * scale))),
                      std::max(1, int(std::round(image.h * scale))));
    return true;
}

bool readMesh(const fs::path &file, Mesh &mesh, std::string &error) {
    std::string bytes;
    if (!readFile(file, bytes, maxObjBytes)) {
        error = "Choose a readable UV-mapped OBJ up to 8 MiB.";
        return false;
    }
    return parseObj(bytes, mesh, error);
}

bool loadPreview(const Preview &entry, Mesh &mesh, Image &image, std::string &error) {
    Mesh loaded;
    Image material{1, 1, {178, 181, 188}};
    const auto fail = [&](const std::string &detail) {
        error = entry.name + ": " + detail;
        return false;
    };
    if (entry.bundled && !bundleFile(entry.model))
        return fail("The bundle needs a regular model.obj file.");
    std::string reason;
    if (!readMesh(entry.model, loaded, reason))
        return fail("Couldn't load the OBJ. " + reason);
    if (!entry.texture.empty()) {
        if (entry.bundled && !bundleFile(entry.texture))
            return fail("The bundle texture is missing or isn't a regular file.");
        if (!readTexture(entry.texture, material, reason))
            return fail("Couldn't load the texture. " + reason);
    }
    mesh = std::move(loaded);
    image = std::move(material);
    error.clear();
    return true;
}

bool readPreviews(const Paths &paths, std::vector<Preview> &entries, std::string &error) {
    error.clear();
    std::error_code ec;
    const auto file = libraryFile(paths);
    const auto status = fs::symlink_status(file, ec);
    if (status.type() == fs::file_type::not_found) {
        entries.clear();
        return true;
    }
    error = "Couldn't read the saved preview list.";
    std::string bytes;
    if (ec || !fs::is_regular_file(status) || !readFile(file, bytes, maxLibraryBytes)) return false;
    // The file contains a flat array of records. Reject excessive nesting before parsing.
    json data;
    try {
        data = json::parse(bytes, [](int depth, json::parse_event_t, json &) {
            if (depth > 3) throw std::invalid_argument("Nested preview records");
            return true;
        }, false);
    } catch (const std::invalid_argument &) {
        return false;
    }
    if (!data.is_array() || data.size() > maxPreviews) return false;
    std::vector<Preview> loaded;
    std::set<std::string> names;
    for (const auto &item : data) {
        if (!item.contains("name") || !item["name"].is_string() ||
            !item.contains("model") || !item["model"].is_string() ||
            !item.contains("texture") || !item["texture"].is_string()) return false;
        Preview entry{item["name"].get<std::string>(), item["model"].get<std::string>(),
                      item["texture"].get<std::string>()};
        if (!validName(entry.name) || !validPath(entry.model) ||
            (!entry.texture.empty() && !validPath(entry.texture)) ||
            !names.insert(entry.name).second) return false;
        loaded.push_back(std::move(entry));
    }
    entries = std::move(loaded);
    error.clear();
    return true;
}

bool addPreview(const Paths &paths, const Preview &entry, std::vector<Preview> &entries, std::string &error) {
    if (!validName(entry.name)) {
        error = "Use a name of 1 to 80 bytes without control characters or ##.";
        return false;
    }
    if (entry.bundled || !validPath(entry.model) || (!entry.texture.empty() && !validPath(entry.texture))) {
        error = "Use a full path for the OBJ and any texture.";
        return false;
    }
    Mesh mesh;
    Image image;
    if (!loadPreview(entry, mesh, image, error)) return false;
    OverlayLock lock(paths, error);
    std::vector<Preview> updated;
    if (!lock || !readPreviews(paths, updated, error)) return false;
    if (updated.size() >= maxPreviews) {
        error = "Remove a saved preview to make room for a new one (32 maximum).";
        return false;
    }
    if (std::any_of(updated.begin(), updated.end(), [&](const Preview &saved) { return saved.name == entry.name; })) {
        error = "A preview already has that name.";
        return false;
    }
    updated.push_back(entry);
    if (!savePreviews(paths, updated, error)) return false;
    entries = std::move(updated);
    return true;
}

bool removePreview(const Paths &paths, const std::string &name, std::vector<Preview> &entries, std::string &error) {
    OverlayLock lock(paths, error);
    std::vector<Preview> updated;
    if (!lock || !readPreviews(paths, updated, error)) return false;
    const auto found = std::find_if(updated.begin(), updated.end(), [&](const Preview &entry) { return entry.name == name; });
    if (found != updated.end()) {
        updated.erase(found);
        if (!savePreviews(paths, updated, error)) return false;
    }
    entries = std::move(updated);
    return true;
}

bool readPreviewBundle(const fs::path &root, bool required, std::vector<Preview> &entries, std::string &error) {
    error.clear();
    entries.clear();
    if (root.empty() && !required) return true;
    std::error_code ec;
    const auto status = fs::symlink_status(root, ec);
    if (status.type() == fs::file_type::not_found && !required) return true;
    const auto base = fs::absolute(root, ec);
    error = "Choose a readable local skin bundle with at most 32 entries.";
    std::vector<Preview> found;
    size_t visited = 0;
    for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
        if (++visited > 128) return false;
        if (!fs::is_directory(it->symlink_status(ec))) continue;
        const auto folder = it->path();
        const auto name = folder.filename().string();
        if (!validName(name) || !validPath(folder / "model.obj")) continue;
        Preview entry{name, folder / "model.obj", {}, true};
        for (const char *filename : {"texture.png", "texture.jpg", "texture.jpeg"}) {
            const auto candidate = folder / filename;
            std::error_code fileError;
            if (fs::symlink_status(candidate, fileError).type() == fs::file_type::not_found) continue;
            if (!entry.texture.empty()) {
                error = name + ": Keep only one bundle texture (PNG or JPEG).";
                return false;
            }
            entry.texture = candidate;
        }
        found.push_back(std::move(entry));
        if (found.size() > maxPreviews) return false;
    }
    if (ec) return false;
    std::sort(found.begin(), found.end(), [](const Preview &a, const Preview &b) { return a.name < b.name; });
    entries = std::move(found);
    error.clear();
    return true;
}
} // namespace skin
