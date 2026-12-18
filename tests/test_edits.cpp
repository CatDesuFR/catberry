#include "../src/media.h"
#include "../src/proc.h"
#include "../src/rpc.h"
#include "test.h"

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
json call(RpcContext &ctx, const json &req) { return dispatchRpc(req.dump(), ctx); }
int runAndWaitQuiet(const std::vector<std::string> &argv) {
    std::string sink;
    return runAndWait(argv, &sink);
}
bool haveFfmpeg() { return findTool("ffmpeg", Paths{}) && findTool("ffprobe", Paths{}); }
} // namespace

void testEdits() {
    fs::path root = fs::temp_directory_path() /
                    ("sao-edits-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    Store store(Paths{(root / "data").string(), (root / "music").string()});
    RpcContext ctx{store, [](double) {}};
    registerBuiltinRpc();

    std::ofstream(root / "c.png", std::ios::binary) << "PNG";
    // Review issue 6: only files the user picked in spotifyao's own dialog.
    json denied = call(ctx, {{"id", 100}, {"method", "saveEdit"}, {"args", {"spotify:track:x", {{"title", ""}, {"artist", ""}, {"coverPath", (root / "c.png").string()}, {"songMs", 1000}}}}});
    CHECK(denied["ok"] == false && denied["error"].get<std::string>().find("wasn't picked") != std::string::npos);
    CHECK(call(ctx, {{"id", 101}, {"method", "importFiles"}, {"args", {{(root / "c.png").string()}}}})["ok"] == false);
    CHECK(call(ctx, {{"id", 102}, {"method", "probeVideo"}, {"args", {(root / "c.png").string()}}})["ok"] == false);
    allowPickedPath((root / "c.png").string());
    json r = call(ctx, {{"id", 1}, {"method", "saveEdit"}, {"args", {"spotify:track:x", {{"title", "T"}, {"artist", ""}, {"coverPath", (root / "c.png").string()}, {"songMs", 1000}}}}});
    CHECK(r["ok"] == true);
    CHECK(r["result"]["title"] == "T" && r["result"]["cover"].get<std::string>().rfind("covers/", 0) == 0);
    r = call(ctx, {{"id", 2}, {"method", "getEdits"}, {"args", json::array()}});
    CHECK(r["result"]["spotify:track:x"]["title"] == "T");

    // Saving again without a new cover keeps the old one.
    r = call(ctx, {{"id", 3}, {"method", "saveEdit"}, {"args", {"spotify:track:x", {{"title", "T2"}, {"artist", "A"}, {"coverPath", ""}, {"songMs", 1000}}}}});
    CHECK(r["result"]["cover"].get<std::string>().rfind("covers/", 0) == 0 && r["result"]["artist"] == "A");

    r = call(ctx, {{"id", 4}, {"method", "resetEdit"}, {"args", {"spotify:track:x"}}});
    CHECK(r["ok"] == true);
    CHECK(call(ctx, {{"id", 5}, {"method", "getEdits"}, {"args", json::array()}})["result"].empty());

    if (haveFfmpeg()) {
        std::string ffmpeg = *findTool("ffmpeg", Paths{});
        fs::path h264 = root / "two-seconds.mp4", hevc = root / "hevc.mp4";
        runAndWaitQuiet({ffmpeg, "-loglevel", "error", "-f", "lavfi", "-i", "testsrc=duration=2:size=64x64:rate=10", "-c:v", "libx264", "-pix_fmt", "yuv420p", h264.string()});
        allowPickedPath(h264.string());
        allowPickedPath(hevc.string());
        json probe = call(ctx, {{"id", 6}, {"method", "probeVideo"}, {"args", {h264.string()}}})["result"];
        CHECK(probe["codec"] == "h264" && probe["durationMs"].get<long long>() >= 1900 && probe["durationMs"].get<long long>() <= 2100);

        // Longer than the song: refused by the helper too.
        r = call(ctx, {{"id", 7}, {"method", "saveEdit"}, {"args", {"spotify:track:y", {{"title", ""}, {"artist", ""}, {"coverPath", h264.string()}, {"songMs", 1000}}}}});
        CHECK(r["ok"] == false && r["error"].get<std::string>().find("longer than the song") != std::string::npos);
        // Spotify plays H.264 here: kept as it is.
        r = call(ctx, {{"id", 8}, {"method", "saveEdit"}, {"args", {"spotify:track:y", {{"title", ""}, {"artist", ""}, {"coverPath", h264.string()}, {"songMs", 2000}, {"playable", {"h264", "vp9"}}}}}});
        CHECK(r["ok"] == true);
        std::string kept = (root / "data" / r["result"]["cover"].get<std::string>()).string();
        allowPickedPath(kept);
        CHECK(call(ctx, {{"id", 81}, {"method", "probeVideo"}, {"args", {kept}}})["result"]["codec"] == "h264");

        // Spotify can't play H.264 (Linux builds): converted to VP9, still an .mp4.
        r = call(ctx, {{"id", 82}, {"method", "saveEdit"}, {"args", {"spotify:track:y", {{"title", ""}, {"artist", ""}, {"coverPath", h264.string()}, {"songMs", 2000}, {"playable", {"vp9", "av1", "vp8"}}}}}});
        CHECK(r["ok"] == true);
        std::string conv = r["result"]["cover"].get<std::string>();
        CHECK(conv.size() > 4 && conv.substr(conv.size() - 4) == ".mp4");
        allowPickedPath((root / "data" / conv).string());
        CHECK(call(ctx, {{"id", 83}, {"method", "probeVideo"}, {"args", {(root / "data" / conv).string()}}})["result"]["codec"] == "vp9");

        // HEVC (nothing plays it) is converted to VP9.
        if (runAndWaitQuiet({ffmpeg, "-loglevel", "error", "-f", "lavfi", "-i", "testsrc=duration=1:size=64x64:rate=10", "-c:v", "libx265", hevc.string()}) == 0) {
            r = call(ctx, {{"id", 9}, {"method", "saveEdit"}, {"args", {"spotify:track:z", {{"title", ""}, {"artist", ""}, {"coverPath", hevc.string()}, {"songMs", 5000}, {"playable", {"h264", "vp9"}}}}}});
            CHECK(r["ok"] == true);
            std::string saved = (root / "data" / r["result"]["cover"].get<std::string>()).string();
            allowPickedPath(saved);
            json after = call(ctx, {{"id", 10}, {"method", "probeVideo"}, {"args", {saved}}})["result"];
            CHECK(after["codec"] == "vp9");
        }
    }
    fs::remove_all(root);
}
