#include "assets.h"

#include "files.h"
#include "ktx.h"
#include "safejson.h"
#include "zip.h"

#include <system_error>

using nlohmann::json;

namespace {
fs::path stateFile(const Paths &p) { return p.data / "asset-overlay.json"; }
fs::path backupOf(const Paths &p, const std::string &apkPath) { return p.backups() / "assetoverlay" / apkPath; }

// A safe relative path that stays inside the overlay: no "..", not absolute, ends in .png.
bool safePath(const std::string &apkPath) {
    if (apkPath.size() < 5 || apkPath.substr(apkPath.size() - 4) != ".png") return false;
    if (apkPath.front() == '/') return false;
    size_t start = 0;
    while (start <= apkPath.size()) {
        size_t slash = apkPath.find('/', start);
        std::string part = apkPath.substr(start, slash == std::string::npos ? slash : slash - start);
        if (part == ".." || part == "." || part.empty()) return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

bool isPng(const std::string &bytes) {
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (bytes.size() < 8) return false;
    for (int i = 0; i < 8; i++)
        if (static_cast<unsigned char>(bytes[i]) != sig[i]) return false;
    return true;
}

// The state: each replaced path with its source file and whether we backed up an
// original that was in the overlay before.
json readState(const Paths &p) {
    std::string text;
    if (!readFile(stateFile(p), text, 4 << 20)) return json::object();
    json j = parseUntrusted(text);
    return j.is_object() ? j : json::object();
}

bool writeState(const Paths &p, const json &j, std::string &error) {
    std::error_code ec;
    fs::create_directories(p.data, ec);
    if (writeFile(stateFile(p), j.dump(2, ' ', false, json::error_handler_t::replace) + "\n")) return true;
    error = "Couldn't write " + stateFile(p).string();
    return false;
}
} // namespace

std::vector<AssetTarget> replaceableAssets() {
    return {
        {"cursor", "Mouse cursor", "The arrow you point and click with.", "content/textures/Cursors/KeyboardMouse/ArrowCursor.png"},
        {"cursor-far", "Cursor (pointing far)", "The cursor when you aim at something out of reach.", "content/textures/Cursors/KeyboardMouse/ArrowFarCursor.png"},
        {"gamepad", "Gamepad pointer", "The pointer shown when you play with a controller.", "content/textures/Cursors/Gamepad/Pointer.png"},
        {"spinner", "Loading spinner", "The spinner on Roblox's loading screen.", "content/textures/ui/LoadingScreen/LoadingSpinner.png"},
    };
}

const AssetTarget *findAsset(const std::string &id) {
    static auto all = replaceableAssets();
    for (auto &t : all)
        if (t.id == id) return &t;
    return nullptr;
}

std::vector<AssetReplacement> loadReplacements(const Paths &paths) {
    std::vector<AssetReplacement> out;
    json state = readState(paths);
    for (auto &[path, info] : state.items())
        if (info.is_object() && info.value("source", "").size())
            out.push_back({path, info["source"].get<std::string>()});
    return out;
}

bool replaceAsset(const Paths &paths, const std::string &apkPath, const fs::path &source, std::string &error) {
    if (!safePath(apkPath)) {
        error = "That isn't a texture Chablis can replace (it must be a .png inside Roblox).";
        return false;
    }
    std::string bytes;
    Image check;
    if (!readFile(source, bytes, 64 << 20)) {
        error = "Couldn't read " + source.string() + ".";
        return false;
    }
    if (!isPng(bytes) || !loadImage(bytes, check, 4096)) {
        error = "Pick a PNG image (at most 4096 pixels wide).";
        return false;
    }
    Zip apk(paths.apk);
    if (!apk.ok()) {
        error = "Couldn't open Roblox to check that texture. Is Sober installed?";
        return false;
    }
    bool exists = false;
    for (auto &n : apk.names())
        if (n == "assets/" + apkPath) { exists = true; break; }
    if (!exists) {
        error = "This Roblox version has no texture at " + apkPath + ".";
        return false;
    }

    json state = readState(paths);
    fs::path over = paths.overlay / apkPath;
    std::error_code ec;
    // Back up a file that was there before Chablis, once.
    bool mine = state.contains(apkPath);
    bool backedUp = mine && state[apkPath].value("backedUp", false);
    if (!mine && fs::exists(over, ec)) {
        std::string old;
        fs::create_directories(backupOf(paths, apkPath).parent_path(), ec);
        if (readFile(over, old) && writeFile(backupOf(paths, apkPath), old)) backedUp = true;
    }
    fs::create_directories(over.parent_path(), ec);
    if (!writeFile(over, bytes)) {
        error = "Couldn't write to " + over.string() + ".";
        return false;
    }
    state[apkPath] = {{"source", source.string()}, {"backedUp", backedUp}};
    return writeState(paths, state, error);
}

bool removeReplacement(const Paths &paths, const std::string &apkPath, std::string &error) {
    json state = readState(paths);
    if (!state.contains(apkPath)) return true;
    std::error_code ec;
    fs::path over = paths.overlay / apkPath, backup = backupOf(paths, apkPath);
    std::string old;
    if (state[apkPath].value("backedUp", false) && readFile(backup, old) && writeFile(over, old)) fs::remove(backup, ec);
    else fs::remove(over, ec);
    state.erase(apkPath);
    return writeState(paths, state, error);
}

void removeAllAssets(const Paths &paths) {
    std::string error;
    for (auto &r : loadReplacements(paths)) removeReplacement(paths, r.apkPath, error);
}
