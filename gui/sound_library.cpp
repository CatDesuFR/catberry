#include "sound_library.h"

#include "audio.h"
#include "../src/fetch.h"

#include <algorithm>
#include <cctype>
#include <fstream>

namespace {
constexpr size_t kMaxBytes = 20u << 20;

std::string extension(const fs::path &name) {
    std::string ext = name.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (ext == ".wav" || ext == ".mp3" || ext == ".flac") return ext;
    return {};
}

bool validName(const fs::path &name) {
    return name == name.filename() && !extension(name).empty();
}

fs::path folder(const Paths &paths) { return paths.data / "sounds"; }
}

std::vector<fs::path> listSounds(const Paths &paths, std::string &error) {
    error.clear();
    std::error_code ec;
    const auto dir = folder(paths);
    auto status = fs::symlink_status(dir, ec);
    if (status.type() == fs::file_type::not_found) return {};
    if (ec || !fs::is_directory(status)) {
        error = "Couldn't open the Chablis sound library.";
        return {};
    }

    std::vector<fs::path> names;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename();
        if (validName(name) && fs::is_regular_file(it->symlink_status(ec))) names.push_back(name);
    }
    if (ec) error = "Couldn't read every entry in the Chablis sound library.";
    std::sort(names.begin(), names.end());
    return names;
}

fs::path librarySoundPath(const Paths &paths, const fs::path &name) {
    if (!validName(name)) return {};
    std::error_code ec;
    auto dir = folder(paths);
    if (!fs::is_directory(fs::symlink_status(dir, ec))) return {};
    auto file = dir / name;
    return fs::is_regular_file(fs::symlink_status(file, ec)) ? file : fs::path{};
}

bool importSound(const Paths &paths, const fs::path &source, std::string &error) {
    const auto name = source.filename();
    const auto ext = extension(name);
    if (ext.empty()) {
        error = "Choose a WAV, MP3 or FLAC file.";
        return false;
    }
    std::error_code ec;
    error = "Couldn't read that audio file.";
    if (!fs::is_regular_file(source, ec)) return false;
    const auto size = fs::file_size(source, ec);
    if (ec) return false;
    if (size > kMaxBytes) {
        error = "Choose an audio file up to 20 MiB.";
        return false;
    }
    std::ifstream in(source, std::ios::binary);
    if (!in) return false;
    std::string bytes(size_t(size) + 1, '\0');
    in.read(bytes.data(), std::streamsize(bytes.size()));
    if (in.bad() || in.gcount() != std::streamsize(size)) return false;
    bytes.resize(size_t(size));
    if (!soundDecodes(bytes, ext, error)) return false;

    const auto dir = folder(paths);
    fs::create_directories(dir, ec);
    error = "Couldn't save the audio to the Chablis sound library.";
    if (ec || !fs::is_directory(fs::symlink_status(dir, ec))) return false;

    // Publish a complete copy in one step and refuse to replace an existing name.
    TempDir staging(dir.string());
    if (staging.path().empty()) return false;
    const auto staged = fs::path(staging.path()) / "sound";
    if (!writeFile(staged, bytes)) return false;
    fs::permissions(staged, fs::perms::owner_read | fs::perms::owner_write, ec);
    if (ec) return false;
    fs::create_hard_link(staged, dir / name, ec);
    if (ec == std::errc::file_exists) error = "A sound with that filename is already in your library.";
    if (ec) return false;
    error.clear();
    return true;
}

bool removeSound(const Paths &paths, const fs::path &name) {
    const auto file = librarySoundPath(paths, name);
    return !file.empty() && removeRegularFile(file);
}
