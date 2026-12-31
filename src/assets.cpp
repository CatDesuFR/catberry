#include "assets.h"

#include "files.h"
#include "ktx.h"
#include "safejson.h"
#include "zip.h"

#include <set>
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
    auto status = fs::symlink_status(stateFile(p), ec);
    if (status.type() == fs::file_type::not_found) return true;
    if (ec || !fs::is_regular_file(status)) return false;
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

bool inGame(const AssetTarget &target, const std::string &game) {
    return target.game.empty() || target.game == game;
}

std::vector<AssetTarget> assetsForGame(const std::string &game) {
    std::vector<AssetTarget> out;
    for (auto &t : replaceableAssets())
        if (inGame(t, game)) out.push_back(t);
    return out;
}

bool loadReplacements(const Paths &paths, std::vector<AssetReplacement> &out, std::string &error) {
    out.clear();
    json state;
    if (!readState(paths, state, error)) return false;
    for (auto &[path, info] : state.items())
        if (info.is_object() && info.contains("source") && info["source"].is_string() && info["source"] != "")
            out.push_back({path, info["source"].get<std::string>()});
    return true;
}

std::vector<AssetReplacement> loadReplacements(const Paths &paths) {
    std::vector<AssetReplacement> out;
    std::string error;
    loadReplacements(paths, out, error);
    return out;
}

bool validTexture(const std::string &bytes) {
    Image check;
    return isPng(bytes) && loadImage(bytes, check, 4096);
}

namespace {
// Existing ancestors must be directories and the target must be a regular
// file or absent. Refuse symlinks, including dangling links.
bool writableTree(const fs::path &root, const fs::path &relative, bool &exists) {
    std::error_code ec;
    fs::path path = root;
    for (const auto &part : relative) {
        auto status = fs::symlink_status(path, ec);
        if (status.type() != fs::file_type::not_found && (ec || !fs::is_directory(status))) return false;
        path /= part;
    }
    auto status = fs::symlink_status(path, ec);
    exists = !ec && fs::is_regular_file(status);
    return exists || status.type() == fs::file_type::not_found;
}

struct PreparedTexture {
    fs::path overlay;
    fs::path backup;
    std::string bytes;
    std::string previous;
    bool existed = false;
    bool needsBackup = false;
    bool remove = false;
};
} // namespace

bool replaceAssets(const Paths &paths, const std::vector<AssetReplacement> &replacements,
                   const std::function<bool(std::string &)> &finish, bool &keepSources, std::string &error, bool resetMissing) {
    keepSources = false;
    if (replacements.empty() && !resetMissing) return finish(error);

    json previous;
    if (!readState(paths, previous, error)) return false;
    json state = previous;
    Zip apk(replacements.empty() ? fs::path{} : paths.apk);
    if (!replacements.empty() && !apk.ok()) {
        error = "Couldn't open Roblox to check the textures. Is Sober installed?";
        return false;
    }
    const auto names = apk.names();
    const std::set<std::string> entries(names.begin(), names.end());
    std::set<std::string> seen;
    std::vector<PreparedTexture> prepared;
    size_t snapshotBudget = 128u << 20;
    for (const auto &[apkPath, source] : replacements) {
        if (!safePath(apkPath) || !seen.insert(apkPath).second || !entries.count("assets/" + apkPath)) {
            error = "This Roblox version doesn't support one of the requested texture replacements.";
            return false;
        }
        prepared.emplace_back();
        auto &item = prepared.back();
        item.overlay = paths.overlay / apkPath;
        item.backup = backupOf(paths, apkPath);
        if (!readFile(source, item.bytes, 64u << 20) || !validTexture(item.bytes)) {
            error = "Couldn't read the texture source as a PNG with sides up to 4096 pixels.";
            return false;
        }
        if (!writableTree(paths.overlay, apkPath, item.existed) ||
            (item.existed && !readFile(item.overlay, item.previous, snapshotBudget))) {
            error = "Couldn't safely read the current overlay for " + apkPath + ".";
            return false;
        }
        snapshotBudget -= item.previous.size();

        bool tracked = state.contains(apkPath);
        const auto info = tracked ? state[apkPath] : json::object();
        if (tracked && (!info.contains("backedUp") || !info["backedUp"].is_boolean())) {
            error = "Couldn't read the texture recovery record for " + apkPath + ".";
            return false;
        }
        item.needsBackup = !tracked && item.existed;
        bool backedUp = tracked && info["backedUp"].get<bool>();
        if (item.needsBackup || backedUp) {
            bool exists = false;
            if (!writableTree(paths.data, fs::path("backups/assetoverlay") / apkPath, exists) || (backedUp && !exists)) {
                error = "Couldn't access the original texture backup for " + apkPath + ".";
                return false;
            }
        }
        state[apkPath] = info;
        state[apkPath]["source"] = source;
        state[apkPath]["backedUp"] = backedUp || item.needsBackup;
    }

    // A build is a complete selection of the supported slots. Restore any
    // previously managed slot missing from the build in the same transaction.
    auto finalState = state;
    std::vector<fs::path> restoredBackups;
    if (resetMissing) {
        for (const auto &target : replaceableAssets()) {
            const auto &path = target.apkPath;
            if (seen.count(path) || !previous.contains(path)) continue;
            const auto &info = previous[path];
            if (!info.contains("backedUp") || !info["backedUp"].is_boolean()) {
                error = "Couldn't read the texture recovery record for " + target.title + ".";
                return false;
            }
            prepared.emplace_back();
            auto &item = prepared.back();
            item.overlay = paths.overlay / path;
            item.backup = backupOf(paths, path);
            item.remove = !info["backedUp"].get<bool>();
            bool backupExists = false;
            if (!writableTree(paths.overlay, path, item.existed) ||
                (item.existed && !readFile(item.overlay, item.previous, snapshotBudget)) ||
                (!item.remove && (!writableTree(paths.data, fs::path("backups/assetoverlay") / path, backupExists) ||
                                  !backupExists || !readFile(item.backup, item.bytes, 64u << 20)))) {
                error = "Couldn't prepare the original " + target.title + " for restoration.";
                return false;
            }
            snapshotBudget -= item.previous.size();
            if (!item.remove) restoredBackups.push_back(item.backup);
            finalState.erase(path);
        }
    }
    if (prepared.empty()) return finish(error);

    std::vector<fs::path> newBackups;
    newBackups.reserve(prepared.size());
    auto removeNewBackups = [&] {
        for (const auto &backup : newBackups) removeRegularFile(backup);
    };
    for (const auto &item : prepared) {
        if (!item.needsBackup) continue;
        if (!writeFile(item.backup, item.previous)) {
            removeNewBackups();
            error = "Couldn't back up a texture already in the overlay. The overlay was left alone.";
            return false;
        }
        newBackups.push_back(item.backup);
    }
    // Record the originals before writing any replacements, including when a
    // process is interrupted between individual atomic file writes.
    if (!writeState(paths, state, error)) {
        removeNewBackups();
        return false;
    }
    keepSources = true;
    size_t written = 0;
    for (const auto &item : prepared) {
        if (!(item.remove ? removeRegularFile(item.overlay) : writeFile(item.overlay, item.bytes))) {
            error = "Couldn't write " + item.overlay.filename().string() + " to the overlay.";
            break;
        }
        ++written;
    }
    if (written == prepared.size() && (finalState == state || writeState(paths, finalState, error)) &&
        finish(error)) {
        for (const auto &backup : restoredBackups) removeRegularFile(backup);
        return true;
    }

    // Restore recovery records before restoring the overlay. If that first
    // write fails, retry on the next restore with the records we can keep.
    if (finalState != state && !writeState(paths, state, error)) {
        error += " Chablis kept the available texture backups.";
        return false;
    }

    bool restored = true;
    while (written) {
        const auto &item = prepared[--written];
        bool ok = item.existed ? writeFile(item.overlay, item.previous) : removeRegularFile(item.overlay);
        restored = restored && ok;
    }
    std::string ignored;
    if (restored && writeState(paths, previous, ignored)) {
        removeNewBackups();
        keepSources = false;
        error += " The previous overlay was restored.";
    } else {
        error += " Rollback was incomplete. Chablis kept the recovery records. Use Restore All Assets to restore the originals.";
    }
    return false;
}

bool replaceAsset(const Paths &paths, const std::string &apkPath, const fs::path &source, std::string &error) {
    bool keepSources;
    return replaceAssets(paths, {{apkPath, source.string()}}, [](std::string &) { return true; }, keepSources, error);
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
