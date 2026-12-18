#pragma once
// yt-dlp downloads, ffprobe/ffmpeg, and finding those tools.
#include "store.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct AudioInfo {
    std::string path, title, artist, album, fileName;
    long long durationMs = 0;
};

std::vector<std::string> ytDlpArgs(const std::string &url, const std::string &outTemplate, const std::string &toolsDir);
// Fraction from a "[download]  42.5% ..." line; -1 for any other line.
double parseYtDlpProgress(const std::string &line);
// The last "ERROR: ..." line of yt-dlp's output, without the prefix.
std::string lastYtDlpError(const std::string &output);
// Full path of a tool: spotifyao's tools folder first (Windows), then PATH.
std::optional<std::string> findTool(const std::string &name, const Paths &p);
// Downloads one SoundCloud track as mp3 into the music folder. Throws with yt-dlp's error.
AudioInfo downloadSoundCloud(const std::string &url, Store &store, const std::string &ytDlp, const std::string &toolsDir,
                             const std::function<void(double)> &progress);
// Title/artist/album/length from the file's tags (ffprobe); empty fields if unknown.
AudioInfo probeAudio(const std::string &path, const Paths &p);
void registerMediaRpc();

// The page may only hand the helper files the user chose in pickFiles (anything
// on this PC can reach Spotify's debugging port, so page input isn't trusted).
void allowPickedPath(const std::string &path);
// Throws unless path was picked.
void requirePicked(const std::string &path);
// https links on soundcloud.com and its subdomains only.
bool isSoundCloudUrl(const std::string &url);
// getEdits, saveEdit, resetEdit, probeVideo (src/edits.cpp).
void registerEditsRpc();
