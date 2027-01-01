#include "texture_library.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace textures {
namespace {
constexpr size_t maxBytes = 60u << 20;
constexpr size_t maxDirectoryEntries = 512;

bool pictureName(const fs::path &file) {
    auto ext = file.extension().string();
    for (char &c : ext)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
}

// Keep the automatic library inside the real folder, even if a path changes
// between listing its name and opening it.
bool readBundled(const fs::path &file, std::string &bytes) {
    const int dir = open(file.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0) return false;
    const int fd = openat(dir, file.filename().c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    close(dir);
    if (fd < 0) return false;
    const auto closeStream = [](FILE *stream) { fclose(stream); };
    const std::unique_ptr<FILE, decltype(closeStream)> stream(fdopen(fd, "rb"), closeStream);
    if (!stream) {
        close(fd);
        return false;
    }
    struct stat status {};
    if (fstat(fd, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size < 0 ||
        static_cast<uintmax_t>(status.st_size) > maxBytes) return false;
    bytes.resize(size_t(status.st_size));
    return fread(bytes.data(), 1, bytes.size(), stream.get()) == bytes.size() &&
           fgetc(stream.get()) == EOF && !ferror(stream.get());
}
} // namespace

std::vector<fs::path> bundledFiles(const fs::path &folder, std::string &error) {
    error.clear();
    if (folder.empty()) return {};
    std::error_code ec;
    const auto status = fs::symlink_status(folder, ec);
    if (status.type() == fs::file_type::not_found) return {};
    const char *unreadable = "Couldn't read local-textures as a regular folder.";
    if (ec || !fs::is_directory(status)) {
        error = unreadable;
        return {};
    }

    std::vector<fs::path> files;
    size_t visited = 0;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (++visited > maxDirectoryEntries) {
            error = "Keep at most 512 files and folders directly in local-textures.";
            return {};
        }
        if (pictureName(it->path()) && fs::is_regular_file(it->symlink_status(ec)))
            files.push_back(it->path());
    }
    if (ec) {
        error = unreadable;
        return {};
    }
    std::sort(files.begin(), files.end());
    if (files.size() > maxEntries) {
        files.resize(maxEntries);
        error = "Showing the first 32 images in local-textures.";
    }
    return files;
}

bool readPicture(const fs::path &file, Image &image, std::string &error, bool keepAlpha, bool bundled) {
    std::string bytes;
    if (!(bundled ? readBundled(file, bytes) : readFile(file, bytes, maxBytes)) ||
        (bytes.compare(0, 8, "\x89PNG\r\n\x1a\n") != 0 && bytes.compare(0, 3, "\xff\xd8\xff") != 0) ||
        !loadImage(bytes, image, 4096, keepAlpha)) {
        error = "Choose a readable PNG or JPEG up to 60 MiB and 4096 pixels per side.";
        return false;
    }
    error.clear();
    return true;
}

Image downsample(const Image &image, int longestSide) {
    const double scale = double(longestSide) / std::max(image.w, image.h);
    if (scale >= 1) return image;
    return resize(image, std::max(1, int(std::round(image.w * scale))),
                  std::max(1, int(std::round(image.h * scale))));
}
} // namespace textures
