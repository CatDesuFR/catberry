#include "place_sounds.h"

#include "launch.h"
#include "safejson.h"

#include <algorithm>
#include <set>
#include <string_view>

using nlohmann::json;

namespace {
constexpr size_t kMaxProfiles = 128;
constexpr auto kMaxPlaceId = "9007199254740991";  // Largest safe Luau integer.
constexpr auto kMaxAssetId = "9223372036854775807";

fs::path profilesFile(const Paths &paths) { return paths.data / "place-sounds.json"; }

bool normalizeId(std::string &id, std::string_view limit) {
    if (id.size() > 32 || id.find_first_not_of("0123456789") != std::string::npos) return false;
    const auto first = id.find_first_not_of('0');
    if (first == std::string::npos) return false;
    id.erase(0, first);
    return id.size() < limit.size() || (id.size() == limit.size() && id <= limit);
}

bool validateProfiles(const PlaceSounds &profiles, std::string &error) {
    if (profiles.size() > kMaxProfiles) {
        error = "Chablis can save up to 128 place profiles.";
        return false;
    }
    std::set<std::string> places;
    for (const auto &profile : profiles) {
        PlaceSoundProfile normalized;
        if (!makePlaceSoundProfile(profile, normalized, error)) return false;
        if (!(normalized == profile)) {
            error = "Saved IDs must use decimal digits without leading zeros.";
            return false;
        }
        if (!places.insert(profile.placeId).second) {
            error = "That Place ID already has a profile. Select it to change its sound.";
            return false;
        }
    }
    return true;
}
} // namespace

bool makePlaceSoundProfile(PlaceSoundProfile draft, PlaceSoundProfile &profile, std::string &error) {
    error.clear();
    const auto control = [](unsigned char ch) { return ch < 32 || ch == 127; };
    if (draft.name.size() > 80 || draft.name.find_first_not_of(' ') == std::string::npos ||
        std::any_of(draft.name.begin(), draft.name.end(), control)) {
        error = "Enter a profile name of up to 80 bytes on one line.";
    } else if (!normalizeId(draft.placeId, kMaxPlaceId)) {
        error = "Enter a positive decimal Place ID up to 9007199254740991.";
    } else if (!normalizeId(draft.assetId, kMaxAssetId)) {
        error = "Enter a positive decimal audio Asset ID up to 9223372036854775807.";
    }
    if (!error.empty()) return false;
    profile = std::move(draft);
    return true;
}

bool loadPlaceSounds(const Paths &paths, PlaceSounds &profiles, std::string &error) {
    error.clear();
    const auto file = profilesFile(paths);
    std::error_code ec;
    const auto status = fs::symlink_status(file, ec);
    if (status.type() == fs::file_type::not_found) {
        profiles.clear();
        return true;
    }
    std::string text;
    if (ec || !fs::is_regular_file(status) || !readFile(file, text, 128u << 10)) {
        error = "Couldn't read the saved place profiles.";
        return false;
    }
    const auto data = parseUntrusted(text);
    if (!data.is_array() || data.size() > kMaxProfiles) {
        error = "Couldn't read the saved place profiles. Check place-sounds.json.";
        return false;
    }
    PlaceSounds loaded;
    for (const auto &entry : data) {
        if (!entry.is_object() || entry.size() != 3 ||
            !entry.contains("name") || !entry["name"].is_string() ||
            !entry.contains("placeId") || !entry["placeId"].is_string() ||
            !entry.contains("assetId") || !entry["assetId"].is_string()) {
            error = "Couldn't read the saved place profiles. Check place-sounds.json.";
            return false;
        }
        loaded.push_back({entry["name"], entry["placeId"], entry["assetId"]});
    }
    if (!validateProfiles(loaded, error)) return false;
    profiles = std::move(loaded);
    return true;
}

bool savePlaceSounds(const Paths &paths, const PlaceSounds &previous, const PlaceSounds &profiles,
                     std::string &error) {
    error.clear();
    if (!validateProfiles(profiles, error)) return false;
    auto data = json::array();
    for (const auto &profile : profiles)
        data.push_back({{"name", profile.name}, {"placeId", profile.placeId}, {"assetId", profile.assetId}});
    std::string text;
    try {
        text = data.dump(2) + "\n";
    } catch (const json::type_error &) {
        error = "Use valid UTF-8 text for profile names.";
        return false;
    }

    // Reuse Chablis's cross-process lock on its data directory.
    OverlayLock lock(paths, error);
    PlaceSounds current;
    if (!lock || !loadPlaceSounds(paths, current, error)) return false;
    if (current != previous) {
        error = "Place profiles changed in another window. Reload profiles before saving.";
        return false;
    }
    if (writeFile(profilesFile(paths), text)) return true;
    error = "Couldn't save the place profiles. Check that the Chablis data folder is writable.";
    return false;
}

bool makePlaceSoundModule(const PlaceSounds &profiles, std::string &script, std::string &error) {
    error.clear();
    if (profiles.empty()) {
        error = "Save at least one place profile before copying the ModuleScript.";
        return false;
    }
    if (!validateProfiles(profiles, error)) return false;

    std::string result = "-- Chablis: put this ModuleScript in ServerScriptService.\n"
                         "-- Call the returned function from your server's confirmed-hit handler.\n"
                         "local soundIds = {\n";
    // Only validated decimal IDs enter the script. Profile names stay in Chablis.
    for (const auto &profile : profiles)
        result += "    [" + profile.placeId + "] = \"rbxassetid://" + profile.assetId + "\",\n";
    result += R"luau(}
local hitSound

return function()
    local soundId = soundIds[game.PlaceId]
    if not soundId then
        return
    end

    if not hitSound then
        hitSound = Instance.new("Sound")
        hitSound.Name = "ChablisConfirmedHit"
        hitSound.SoundId = soundId
        hitSound.Parent = game:GetService("SoundService")
    end

    hitSound:Stop()
    hitSound:Play()
end
)luau";
    script = std::move(result);
    return true;
}
