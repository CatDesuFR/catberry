#include "sky_library.h"

#include "json.hpp"
#include "launch.h"
#include "sky.h"

#include <algorithm>
#include <set>

using nlohmann::json;

namespace {
constexpr size_t kMaxSkies = 100;
constexpr size_t kMaxLibraryBytes = 2u << 20;

fs::path libraryFile(const Paths &paths) { return paths.data / "sky-library.json"; }

bool saveLibrary(const Paths &paths, const std::vector<LocalSky> &skies, std::string &message) {
    json data = json::array();
    for (const auto &sky : skies) data.push_back({{"name", sky.name}, {"folder", sky.folder.string()}});
    try {
        const auto bytes = data.dump(2) + "\n";
        if (bytes.size() <= kMaxLibraryBytes && writeFile(libraryFile(paths), bytes)) return true;
    } catch (const json::type_error &) {
        message = "A sky name or folder path isn't valid UTF-8.";
        return false;
    }
    message = "Couldn't save the local sky library.";
    return false;
}
}

bool readLocalSkies(const Paths &paths, std::vector<LocalSky> &skies, std::string &message) {
    message.clear();
    const auto file = libraryFile(paths);
    std::error_code ec;
    const auto status = fs::symlink_status(file, ec);
    if (status.type() == fs::file_type::not_found) {
        skies.clear();
        return true;
    }
    message = "Couldn't read the local sky library.";
    std::string bytes;
    if (ec || !fs::is_regular_file(status) || !readFile(file, bytes, kMaxLibraryBytes)) return false;
    const auto data = json::parse(bytes, nullptr, false);
    if (!data.is_array() || data.size() > kMaxSkies) return false;
    std::vector<LocalSky> loaded;
    std::set<fs::path> folders;
    for (const auto &entry : data) {
        if (!entry.contains("name") || !entry["name"].is_string() ||
            !entry.contains("folder") || !entry["folder"].is_string()) return false;
        LocalSky sky{entry["name"].get<std::string>(), entry["folder"].get<std::string>()};
        if (sky.name.empty() || !sky.folder.is_absolute() ||
            sky.folder.native().find('\0') != std::string::npos || !folders.insert(sky.folder).second) return false;
        loaded.push_back(std::move(sky));
    }
    skies = std::move(loaded);
    message.clear();
    return true;
}

bool registerLocalSkies(const Paths &paths, const fs::path &folder, bool batch,
                        std::vector<LocalSky> &skies, std::string &choice, std::string &message) {
    choice.clear();
    std::error_code ec;
    const auto root = fs::canonical(folder, ec);
    if (ec || !fs::is_directory(root, ec)) {
        message = "Choose a readable sky folder.";
        return false;
    }
    std::vector<fs::path> folders;
    if (batch) {
        for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            if (fs::is_directory(it->symlink_status(ec))) folders.push_back(it->path());
            if (ec || folders.size() > kMaxSkies) break;
        }
        if (ec || folders.empty() || folders.size() > kMaxSkies) {
            message = "Choose a folder containing 1 to 100 sky subfolders.";
            return false;
        }
        std::sort(folders.begin(), folders.end());
    } else {
        folders.push_back(root);
    }

    std::vector<LocalSky> added;
    for (const auto &source : folders) {
        std::array<fs::path, 6> files;
        std::array<Image, 6> faces;
        if (!skyFaceFiles(source, files, message) || !loadFaces(source, faces, message)) {
            message = source.filename().string() + " — " + message;
            return false;
        }
        added.push_back({source.filename().string(), source});
    }

    OverlayLock lock(paths, message);
    std::vector<LocalSky> updated;
    if (!lock || !readLocalSkies(paths, updated, message)) return false;
    size_t count = 0;
    for (const auto &sky : added) {
        if (std::none_of(updated.begin(), updated.end(), [&](const LocalSky &entry) { return entry.folder == sky.folder; })) {
            updated.push_back(sky);
            ++count;
        }
    }
    if (updated.size() > kMaxSkies) {
        message = "The local sky library can hold up to 100 skies.";
        return false;
    }
    if (count && !saveLibrary(paths, updated, message)) return false;
    skies = std::move(updated);
    choice = added.front().choice();
    message = count == 0 ? "These folders are already in your local sky library." :
              count == 1 ? "Added one sky to your local sky library." :
              "Added " + std::to_string(count) + " skies to your local sky library.";
    return true;
}

bool unregisterLocalSky(const Paths &paths, const std::string &choice,
                        std::vector<LocalSky> &skies, std::string &message) {
    OverlayLock lock(paths, message);
    std::vector<LocalSky> updated;
    if (!lock || !readLocalSkies(paths, updated, message)) return false;
    const auto entry = std::find_if(updated.begin(), updated.end(), [&](const LocalSky &sky) { return sky.choice() == choice; });
    if (entry != updated.end()) {
        updated.erase(entry);
        if (!saveLibrary(paths, updated, message)) return false;
    }
    skies = std::move(updated);
    message = "Removed the entry from your local sky library.";
    return true;
}
