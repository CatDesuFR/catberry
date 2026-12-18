// Local edits: title, artist and cover overrides per song, kept in edits.json + covers/.
#include "media.h"
#include "proc.h"
#include "rpc.h"

#include <cstdio>
#include <filesystem>
#include <random>
#include <stdexcept>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
std::string mmss(long long ms) {
    long long s = (ms + 500) / 1000;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%lld:%02lld", s / 60, s % 60);
    return buf;
}

struct VideoInfo {
    long long durationMs = 0;
    std::string codec;
};

VideoInfo probeVideo(const std::string &path, const Paths &p) {
    auto ffprobe = findTool("ffprobe", p);
    if (!ffprobe) throw std::runtime_error("ffprobe isn't installed, so MP4 covers can't be checked");
    std::string out;
    runAndWait({*ffprobe, "-v", "quiet", "-print_format", "json", "-show_format", "-show_streams", path}, &out);
    json j = json::parse(out, nullptr, false);
    if (!j.is_object()) throw std::runtime_error("That file isn't a video spotifyao can read");
    VideoInfo v;
    for (const json &s : j.value("streams", json::array()))
        if (s.value("codec_type", "") == "video") {
            v.codec = s.value("codec_name", "");
            break;
        }
    if (v.codec.empty()) throw std::runtime_error("That file has no video in it");
    try {
        v.durationMs = static_cast<long long>(std::stod(j["format"].value("duration", "0")) * 1000 + 0.5);
    } catch (...) {
    }
    return v;
}

// Codecs Spotify's built-in Chromium plays everywhere. H.264 is missing from its
// Linux builds, so the page says what it can play; anything else becomes VP9.
bool playableCodec(const std::string &codec, const json &playable) {
    if (playable.is_array() && !playable.empty()) {
        for (const json &c : playable)
            if (c.is_string() && c.get<std::string>() == codec) return true;
        return false;
    }
    return codec == "vp9" || codec == "vp8" || codec == "av1";
}

std::string lower(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Copies a picked cover into covers/, checking and converting MP4s. Returns "covers/<name>".
std::string saveCoverFile(Store &store, const std::string &path, long long songMs, const json &playable) {
    if (lower(fs::path(path).extension().string()) != ".mp4") return store.saveCover(path);
    VideoInfo v = probeVideo(path, store.paths());
    auto tooLong = [&](long long ms) {
        return std::runtime_error("That video is " + mmss(ms) + ", longer than the song (" + mmss(songMs) +
                                  "). Pick one that's the same length or shorter.");
    };
    if (songMs > 0 && v.durationMs > songMs) throw tooLong(v.durationMs);
    if (playableCodec(v.codec, playable)) return store.saveCover(path);

    auto ffmpeg = findTool("ffmpeg", store.paths());
    if (!ffmpeg) throw std::runtime_error("That video needs converting, and ffmpeg isn't installed");
    fs::path dir = fs::path(store.paths().data) / "covers";
    fs::create_directories(dir);
    fs::path tmp = dir / (".convert-" + std::to_string(std::mt19937_64{std::random_device{}()}()) + ".mp4");
    std::string log;
    int code = runAndWait({*ffmpeg, "-y", "-loglevel", "error", "-i", path, "-vf", "scale='min(720,iw)':-2", "-c:v", "libvpx-vp9",
                           "-b:v", "0", "-crf", "34", "-deadline", "realtime", "-cpu-used", "8", "-row-mt", "1", "-an",
                           "-movflags", "+faststart", tmp.string()},
                          &log);
    std::error_code ec;
    if (code != 0) {
        fs::remove(tmp, ec);
        throw std::runtime_error("Couldn't convert that video: " + log.substr(0, 200));
    }
    std::string saved;
    try {
        VideoInfo after = probeVideo(tmp.string(), store.paths());
        if (songMs > 0 && after.durationMs > songMs) throw tooLong(after.durationMs);
        saved = store.saveCover(tmp.string());
    } catch (...) {
        fs::remove(tmp, ec);
        throw;
    }
    fs::remove(tmp, ec);
    return saved;
}

json editJson(const Edit &e) { return {{"title", e.title}, {"artist", e.artist}, {"cover", e.cover}}; }
} // namespace

void registerEditsRpc() {
    registerRpc("getEdits", [](const json &, RpcContext &ctx) -> json {
        json out = json::object();
        for (auto &[uri, e] : ctx.store.edits()) out[uri] = editJson(e);
        return out;
    });
    registerRpc("probeVideo", [](const json &args, RpcContext &ctx) -> json {
        requirePicked(args.at(0).get<std::string>());
        VideoInfo v = probeVideo(args.at(0).get<std::string>(), ctx.store.paths());
        return {{"durationMs", v.durationMs}, {"codec", v.codec}, {"playable", playableCodec(v.codec, args.size() > 1 ? args[1] : json())}};
    });
    registerRpc("saveEdit", [](const json &args, RpcContext &ctx) -> json {
        std::string uri = args.at(0).get<std::string>();
        const json &in = args.at(1);
        auto edits = ctx.store.edits();
        Edit e = edits.count(uri) ? edits[uri] : Edit{};
        e.title = in.value("title", "");
        e.artist = in.value("artist", "");
        std::string cover = in.value("coverPath", "");
        if (!cover.empty()) requirePicked(cover);
        if (!cover.empty()) e.cover = saveCoverFile(ctx.store, cover, in.value("songMs", 0LL), in.value("playable", json::array()));
        if (e.title.empty() && e.artist.empty() && e.cover.empty()) ctx.store.resetEdit(uri);
        else ctx.store.setEdit(uri, e);
        return editJson(e);
    });
    registerRpc("resetEdit", [](const json &args, RpcContext &ctx) -> json {
        ctx.store.resetEdit(args.at(0).get<std::string>());
        return true;
    });
}
