#include "covers.h"

#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
const std::string kPrefix = "https://xpui.app.spotify.com/spotifyao/covers/";

std::string contentType(const std::string &ext) {
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "webp") return "image/webp";
    if (ext == "gif") return "image/gif";
    if (ext == "mp4") return "video/mp4";
    return "";
}

// "<16 hex>.<ext>" with a known ext; anything else is refused.
bool validName(const std::string &name, std::string &ext) {
    if (name.size() < 18 || name[16] != '.') return false;
    for (int i = 0; i < 16; ++i)
        if (!std::isxdigit(static_cast<unsigned char>(name[i]))) return false;
    ext = name.substr(17);
    for (char &c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return !contentType(ext).empty();
}

CoverResponse notFound() { return {404, {{"Content-Type", "text/plain"}}, "not found"}; }
} // namespace

CoverResponse coverResponse(const std::string &coversDir, const std::string &url, const std::string &rangeHeader) {
    if (url.rfind(kPrefix, 0) != 0) return notFound();
    std::string name = url.substr(kPrefix.size());
    name = name.substr(0, name.find_first_of("?#"));
    std::string ext;
    if (!validName(name, ext)) return notFound();
    fs::path file = fs::path(coversDir) / name;
    std::error_code ec;
    uint64_t size = fs::file_size(file, ec);
    if (ec) return notFound();

    std::string type = contentType(ext);
    uint64_t from = 0, to = size ? size - 1 : 0;
    bool ranged = rangeHeader.rfind("bytes=", 0) == 0;
    if (ranged) {
        std::string spec = rangeHeader.substr(6);
        size_t dash = spec.find('-');
        try {
            from = std::stoull(spec.substr(0, dash));
            if (dash != std::string::npos && dash + 1 < spec.size()) to = std::stoull(spec.substr(dash + 1));
        } catch (...) {
            ranged = false;
            from = 0;
        }
        if (ranged && (from >= size || to < from))
            return {416, {{"Content-Range", "bytes */" + std::to_string(size)}}, ""};
        if (to >= size) to = size - 1;
    }
    if (ranged && to - from + 1 > kMaxCoverChunk) to = from + kMaxCoverChunk - 1;

    std::ifstream in(file, std::ios::binary);
    in.seekg(static_cast<std::streamoff>(from));
    std::string body(size ? static_cast<size_t>(to - from + 1) : 0, '\0');
    in.read(body.data(), static_cast<std::streamsize>(body.size()));
    CoverResponse r{ranged ? 206 : 200,
                    {{"Content-Type", type}, {"Accept-Ranges", "bytes"}, {"Cache-Control", "no-cache"}},
                    std::move(body)};
    if (ranged) r.headers.push_back({"Content-Range", "bytes " + std::to_string(from) + "-" + std::to_string(to) + "/" +
                                                          std::to_string(size)});
    return r;
}
