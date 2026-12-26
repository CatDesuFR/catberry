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
    if (apkPath.front() == '/' || apkPath.find('\0') != std::string::npos) return false;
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
bool readState(const Paths &p, json &state) {
    std::error_code ec;
    state = json::object();
    if (!fs::exists(stateFile(p), ec)) return !ec;
    std::string text;
    if (!readFile(stateFile(p), text, 4 << 20)) return false;
    state = parseUntrusted(text);
    return state.is_object();
}

bool readState(const Paths &p, json &state, std::string &error) {
    if (readState(p, state)) return true;
    error = "Couldn't read Chablis's texture recovery records in " + stateFile(p).string() + ".";
    return false;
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
    json state;
    if (!readState(paths, state)) return out;
    for (auto &[path, info] : state.items())
        if (info.is_object() && info.contains("source") && info["source"].is_string() && info["source"] != "")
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

    json state;
    if (!readState(paths, state, error)) return false;
    fs::path over = paths.overlay / apkPath;
    std::error_code ec;
    bool mine = state.contains(apkPath);
    if (mine && (!state[apkPath].contains("backedUp") || !state[apkPath]["backedUp"].is_boolean())) {
        error = "Couldn't read the texture recovery record for " + apkPath + ".";
        return false;
    }
    bool backedUp = mine && state[apkPath]["backedUp"].get<bool>();
    // Protect a file that was there before Chablis. If it can't be safely backed
    // up, refuse rather than overwrite it.
    if (!mine && fs::exists(over, ec)) {
        std::string old;
        fs::create_directories(backupOf(paths, apkPath).parent_path(), ec);
        if (!readFile(over, old) || !writeFile(backupOf(paths, apkPath), old)) {
            error = "Couldn't back up the texture already at " + apkPath + ", so Chablis left it alone. Nothing was changed.";
            return false;
        }
        backedUp = true;
    }
    // Record how to undo before overwriting, so an interrupted write never leaves
    // a replaced file with no way back.
    json previous = state;
    state[apkPath] = {{"source", source.string()}, {"backedUp", backedUp}};
    if (!writeState(paths, state, error)) return false;
    fs::create_directories(over.parent_path(), ec);
    if (!writeFile(over, bytes)) {
        error = "Couldn't write to " + over.string() + ".";
        std::string ignore;
        writeState(paths, previous, ignore);  // the original is untouched; drop the record
        return false;
    }
    return true;
}

bool removeReplacement(const Paths &paths, const std::string &apkPath, std::string &error) {
    json state;
    if (!readState(paths, state, error)) return false;
    if (!state.contains(apkPath)) return true;
    const auto &record = state[apkPath];
    if (!safePath(apkPath) || !record.contains("backedUp") || !record["backedUp"].is_boolean()) {
        error = "Chablis kept an invalid texture recovery record for " + apkPath + ".";
        return false;
    }
    bool backedUp = record["backedUp"].get<bool>();
    std::error_code ec;
    fs::path over = paths.overlay / apkPath, backup = backupOf(paths, apkPath);
    if (backedUp) {
        // Put the user's original back. If that fails, keep the record and the
        // backup so the undo can be tried again instead of losing the original.
        std::string old;
        if (!readFile(backup, old) || !writeFile(over, old)) {
            error = "Couldn't restore the original texture for " + apkPath + ". Chablis kept its backup, so you can try again.";
            return false;
        }
    } else {
        // Nothing was there before Chablis; removing our overlay file is the restore.
        if (!removeRegularFile(over)) {
            error = "Couldn't remove the Chablis texture at " + apkPath + ".";
            return false;
        }
    }
    state.erase(apkPath);
    if (!writeState(paths, state, error)) return false;
    if (backedUp) fs::remove(backup, ec);
    return true;
}

bool removeAllAssets(const Paths &paths, std::string &error) {
    json state;
    if (!readState(paths, state, error)) return false;
    bool ok = true;
    for (auto it = state.begin(); it != state.end(); ++it) {
        std::string e;
        if (!removeReplacement(paths, it.key(), e)) {
            ok = false;
            if (error.empty()) error = e;
        }
    }
    return ok;
}
