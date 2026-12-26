#include "audio.h"

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include "../third_party/miniaudio.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#ifdef _WIN32
#include <windows.h>
#endif

namespace {
ma_engine g_engine;
bool g_engineReady = false, g_engineFailed = false;
ma_sound g_sound;
bool g_soundLoaded = false;
std::string g_file;
bool g_muted = false;

bool engine() {
    if (g_engineReady) return true;
    if (g_engineFailed) return false;
    if (ma_engine_init(nullptr, &g_engine) != MA_SUCCESS) {
        g_engineFailed = true;  // no sound device: stay quiet, don't retry every frame
        return false;
    }
    g_engineReady = true;
    return true;
}

void unload() {
    if (!g_soundLoaded) return;
    ma_sound_stop(&g_sound);
    ma_sound_uninit(&g_sound);
    g_soundLoaded = false;
    g_file.clear();
}
} // namespace

bool songPlay(const std::string &file) {
    if (g_soundLoaded && g_file == file) {
        return ma_sound_seek_to_pcm_frame(&g_sound, 0) == MA_SUCCESS &&
               ma_sound_start(&g_sound) == MA_SUCCESS;
    }
    unload();
    if (!engine()) return false;
    const ma_uint32 flags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, 0, file.c_str(), -1, nullptr, 0);
    std::wstring wide(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, file.c_str(), -1, wide.data(), n);
    ma_result r = ma_sound_init_from_file_w(&g_engine, wide.c_str(), flags, nullptr, nullptr, &g_sound);
#else
    ma_result r = ma_sound_init_from_file(&g_engine, file.c_str(), flags, nullptr, nullptr, &g_sound);
#endif
    if (r != MA_SUCCESS) return false;
    g_soundLoaded = true;
    g_file = file;
    ma_sound_set_looping(&g_sound, MA_FALSE);
    ma_sound_set_volume(&g_sound, g_muted ? 0.f : 1.f);
    return ma_sound_start(&g_sound) == MA_SUCCESS;
}

void songStop() { unload(); }

void songStop(const std::string &file) {
    if (g_file == file) unload();
}

bool soundDecodes(const std::string &bytes, const std::string &extension, std::string &error) {
    auto config = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (extension == ".wav") config.encodingFormat = ma_encoding_format_wav;
    else if (extension == ".mp3") config.encodingFormat = ma_encoding_format_mp3;
    else if (extension == ".flac") config.encodingFormat = ma_encoding_format_flac;
    else return false;

    error = "Couldn't decode that audio. Check that the file is complete and matches its extension.";
    ma_decoder decoder{};
    if (ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder) != MA_SUCCESS) return false;
    const ma_uint32 channels = decoder.outputChannels;
    const ma_uint32 rate = decoder.outputSampleRate;
    const ma_uint64 limit = ma_uint64(rate) * 120;
    ma_uint64 frames = 0, expected = 0;
    ma_result result = MA_ERROR;
    if (channels >= 1 && channels <= 2 && rate > 0 && rate <= 192000) {
        ma_decoder_get_length_in_pcm_frames(&decoder, &expected);  // zero if unknown
        if (expected <= limit) {
            float pcm[4096 * 2];
            do {
                ma_uint64 read = 0;
                result = ma_decoder_read_pcm_frames(&decoder, pcm, 4096, &read);
                frames += read;
                if (!read) break;
            } while (result == MA_SUCCESS && frames <= limit);
        }
    } else error = "Use mono or stereo audio with a sample rate up to 192 kHz.";
    ma_decoder_uninit(&decoder);
    if (frames > limit || expected > limit) error = "Choose audio no longer than 2 minutes.";
    else if (result == MA_AT_END && frames > 0 && (expected == 0 || frames == expected)) {
        error.clear();
        return true;
    }
    return false;
}

void songSetMuted(bool muted) {
    g_muted = muted;
    if (g_soundLoaded) ma_sound_set_volume(&g_sound, muted ? 0.f : 1.f);
}

bool songMuted() { return g_muted; }

void songShutdown() {
    unload();
    if (g_engineReady) ma_engine_uninit(&g_engine);
    g_engineReady = false;
}
