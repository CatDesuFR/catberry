#include "../src/covers.h"
#include "test.h"

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
std::string header(const CoverResponse &r, const std::string &name) {
    for (auto &[k, v] : r.headers)
        if (k == name) return v;
    return "";
}
} // namespace

void testCovers() {
    fs::path dir = fs::temp_directory_path() /
                   ("sao-covers-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    std::string video(5 * 1024 * 1024, 'v');
    std::ofstream(dir / "0123456789abcdef.mp4", std::ios::binary) << video;
    std::ofstream(dir / "fedcba9876543210.png", std::ios::binary) << "PNG";
    const std::string base = "https://xpui.app.spotify.com/spotifyao/covers/";

    CoverResponse r = coverResponse(dir.string(), base + "fedcba9876543210.png", "");
    CHECK(r.status == 200 && r.body == "PNG" && header(r, "Content-Type") == "image/png");

    r = coverResponse(dir.string(), base + "0123456789abcdef.mp4", "bytes=0-");
    CHECK(r.status == 206 && r.body.size() == 2 * 1024 * 1024);
    CHECK(header(r, "Content-Range") == "bytes 0-2097151/5242880");
    CHECK(header(r, "Content-Type") == "video/mp4" && header(r, "Accept-Ranges") == "bytes");

    r = coverResponse(dir.string(), base + "0123456789abcdef.mp4", "bytes=5242870-5242879");
    CHECK(r.status == 206 && r.body.size() == 10 && header(r, "Content-Range") == "bytes 5242870-5242879/5242880");

    r = coverResponse(dir.string(), base + "0123456789abcdef.mp4", "bytes=9999999-");
    CHECK(r.status == 416);

    // Only covers/<16 hex>.<ext> is served: no other paths, no escaping the folder.
    CHECK(coverResponse(dir.string(), base + "../edits.json", "").status == 404);
    CHECK(coverResponse(dir.string(), base + "0123456789abcdef.mp4/..", "").status == 404);
    CHECK(coverResponse(dir.string(), "https://xpui.app.spotify.com/spotifyao/other", "").status == 404);
    CHECK(coverResponse(dir.string(), base + "aaaaaaaaaaaaaaaa.png", "").status == 404); // missing file
    CHECK(coverResponse(dir.string(), base + "fedcba9876543210.png?v=2", "").status == 200); // query ignored

    fs::remove_all(dir);
}
