#include "sound.h"

#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#undef L
#undef C
#undef R
#pragma GCC diagnostic pop

static constexpr int kMaxSeconds = 600;

bool soundId(const std::string &id, int &channels, int &rate) {
    const auto p = split(id, '-');
    if (p.size() != 3 || p[0].size() != 16 || p[0].find_first_not_of("0123456789abcdef") != std::string::npos) return false;
    if ((p[1] != "1" && p[1] != "2") || p[2].empty() || p[2].size() > 5 || p[2].find_first_not_of("0123456789") != std::string::npos) return false;
    channels = std::stoi(p[1]), rate = std::stoi(p[2]);
    return rate >= 8000 && rate <= 48000;
}

Sound readSound(const fs::path &file) {
    const std::string name = text(file.filename());
    std::string data;
    if (!readFile(file, data, 512u << 20)) throw Fail("Could not read " + name + ".");
    ma_decoder_config want = ma_decoder_config_init(ma_format_s16, 0, 0);
    ma_decoder dec;
    if (ma_decoder_init_memory(data.data(), data.size(), &want, &dec) != MA_SUCCESS) throw Fail(name + " is not a sound Olive can read (WAV, MP3, OGG or FLAC).");
    Sound s;
    const int had = int(dec.outputChannels);
    s.rate = int(dec.outputSampleRate), s.channels = std::min(had, 2);
    std::vector<int16_t> part(4096 * size_t(had));
    for (;;) {
        ma_uint64 n = 0;
        const ma_result r = ma_decoder_read_pcm_frames(&dec, part.data(), 4096, &n);
        for (size_t i = 0; i < n; i++) for (int c = 0; c < s.channels; c++) s.samples.push_back(part[i * size_t(had) + size_t(c)]);
        if (s.seconds() > kMaxSeconds || s.samples.size() > size_t(kMaxSeconds) * 48000 * 2) { ma_decoder_uninit(&dec); throw Fail(name + " is longer than 10 minutes."); }
        if (r != MA_SUCCESS || n == 0) break;
    }
    ma_decoder_uninit(&dec);
    if (s.samples.empty()) throw Fail("There is no sound in " + name + ".");
    return s;
}

Sound converted(const Sound &s, int channels, int rate) {
    if (s.channels == channels && s.rate == rate) return s;
    Sound out{channels, rate, {}};
    const ma_uint64 have = s.samples.size() / size_t(s.channels);
    const ma_uint64 most = ma_convert_frames(nullptr, 0, ma_format_s16, ma_uint32(channels), ma_uint32(rate), s.samples.data(), have, ma_format_s16, ma_uint32(s.channels), ma_uint32(s.rate));
    out.samples.resize(size_t(most) * size_t(channels));
    const ma_uint64 made = ma_convert_frames(out.samples.data(), most, ma_format_s16, ma_uint32(channels), ma_uint32(rate), s.samples.data(), have, ma_format_s16, ma_uint32(s.channels), ma_uint32(s.rate));
    out.samples.resize(size_t(made) * size_t(channels));
    if (out.samples.empty()) throw Fail("The sound could not be converted.");
    return out;
}

std::string wav(const Sound &s) {
    auto le = [](uint32_t v, int n) { std::string b; for (int i = 0; i < n; i++) b += char(v >> (8 * i)); return b; };
    const uint32_t data = uint32_t(s.samples.size() * 2), block = uint32_t(s.channels * 2);
    std::string out = "RIFF" + le(36 + data, 4) + "WAVEfmt " + le(16, 4) + le(1, 2) + le(uint32_t(s.channels), 2) + le(uint32_t(s.rate), 4) + le(uint32_t(s.rate) * block, 4) + le(block, 2) + le(16, 2) + "data" + le(data, 4);
    for (int16_t v : s.samples) out += char(v & 255), out += char(uint16_t(v) >> 8);
    return out;
}

std::vector<Heard> heardSounds(const fs::path &mods) {
    std::vector<std::pair<long long, Heard>> found;
    const auto j = nlohmann::json::parse(readOrEmpty(mods / "sounds-heard.json", 64 << 20), nullptr, false);
    if (j.is_array())
        for (auto &x : j) {
            Heard h;
            int c, r;
            if (!x.is_object() || !x.contains("id") || !x["id"].is_string() || !soundId(h.id = x["id"], c, r)) continue;
            auto num = [&](const char *k) { return x.contains(k) && x[k].is_number() ? x[k].get<double>() : 0.0; };
            h.seconds = float(num("seconds")), h.times = int(num("count"));
            found.push_back({(long long)num("last_ms"), h});
        }
    std::stable_sort(found.begin(), found.end(), [](auto &a, auto &b) { return a.first > b.first; });
    std::vector<Heard> out;
    for (auto &f : found) out.push_back(f.second);
    return out;
}

// --- playing -----------------------------------------------------------------------------

namespace {
ma_device g_device;
bool g_open = false;
std::mutex g_lock;
Sound g_now;
size_t g_at = 0;
void fill(ma_device *, void *out, const void *, ma_uint32 frames) {
    std::lock_guard<std::mutex> hold(g_lock);
    auto to = static_cast<int16_t *>(out);
    for (size_t i = 0; i < size_t(frames) * 2; i++) to[i] = g_at < g_now.samples.size() ? g_now.samples[g_at++] : 0;
}
} // namespace

bool play(const Sound &s) {
    if (!g_open) {
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_s16, c.playback.channels = 2, c.sampleRate = 48000, c.dataCallback = fill;
        if (ma_device_init(nullptr, &c, &g_device) != MA_SUCCESS) return false;
        g_open = true;
    }
    Sound ready = converted(s, 2, 48000);
    {
        std::lock_guard<std::mutex> hold(g_lock);
        g_now = std::move(ready), g_at = 0;
    }
    return ma_device_start(&g_device) == MA_SUCCESS;
}
bool playing() { std::lock_guard<std::mutex> hold(g_lock); return g_at < g_now.samples.size(); }
void stopPlaying() { std::lock_guard<std::mutex> hold(g_lock); g_at = g_now.samples.size(); }
void endSound() { if (g_open) ma_device_uninit(&g_device), g_open = false; }
