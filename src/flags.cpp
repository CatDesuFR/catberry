#include "flags.h"

#include <cstdlib>
#include <cstring>

const std::vector<FlagInfo> &knownFlags() {
    static const std::vector<FlagInfo> flags = {
        {"FIntDebugForceMSAASamples", "Edge smoothing: 1, 2, 4 or 8 samples. Higher looks smoother and costs frames.", false, 0, 8, "4"},
        {"DFFlagTextureQualityOverrideEnabled", "Lets the texture quality flag below take effect.", true, 0, 1, "true"},
        {"DFIntTextureQualityOverride", "Texture quality, from 0 (lowest) to 3 (highest).", false, 0, 3, "3"},
        {"DFIntDebugFRMQualityLevelOverride", "Locks the graphics quality level, from 1 to 21.", false, 1, 21, nullptr},
        {"FFlagDebugGraphicsPreferVulkan", "Asks Roblox to draw with Vulkan.", true, 0, 1, nullptr},
        {"FFlagDebugGraphicsPreferOpenGL", "Asks Roblox to draw with OpenGL.", true, 0, 1, nullptr},
        {"FFlagDebugGraphicsPreferD3D11", "Asks Roblox to draw with Direct3D 11 (Windows only).", true, 0, 1, nullptr},
        {"DFFlagDebugPauseVoxelizer", "Stops updating voxel lighting. Faster, but lights and shadows can look wrong.", true, 0, 1, nullptr},
        {"FFlagDebugSkyGray", "Replaces the sky with plain grey. Hides custom skies too.", true, 0, 1, nullptr},
        {"DFFlagDisableDPIScale", "Ignores the display's scaling.", true, 0, 1, nullptr},
        {"FFlagHandleAltEnterFullscreenManually", "Roblox handles Alt+Enter itself.", true, 0, 1, "false"},
        {"FIntFRMMaxGrassDistance", "How far away grass is drawn at most. 0 turns grass off.", false, 0, 10000, nullptr},
        {"FIntFRMMinGrassDistance", "How far away grass is drawn at least.", false, 0, 10000, nullptr},
        {"FIntGrassMovementReducedMotionFactor", "How much grass moves when reduced motion is on.", false, 0, 1000, nullptr},
        {"DFIntCSGLevelOfDetailSwitchingDistance", "Distance at which built shapes lose detail.", false, 0, 100000, nullptr},
        {"DFIntCSGLevelOfDetailSwitchingDistanceL12", "Distance for detail step 1 to 2.", false, 0, 100000, nullptr},
        {"DFIntCSGLevelOfDetailSwitchingDistanceL23", "Distance for detail step 2 to 3.", false, 0, 100000, nullptr},
        {"DFIntCSGLevelOfDetailSwitchingDistanceL34", "Distance for detail step 3 to 4.", false, 0, 100000, nullptr},
    };
    return flags;
}

const FlagInfo *findFlag(const std::string &name) {
    for (auto &f : knownFlags())
        if (name == f.name) return &f;
    return nullptr;
}

const std::vector<Preset> &presets() {
    static const std::vector<Preset> list = {
        {"Normal", "Roblox's own settings: no flags.", {}},
        {"FPS Boost", "Simpler lighting, no edge smoothing, no grass, medium detail. Textures stay.",
         {{"FIntDebugForceMSAASamples", "1"}, {"DFFlagDebugPauseVoxelizer", "true"}, {"DFIntDebugFRMQualityLevelOverride", "10"},
          {"FIntFRMMaxGrassDistance", "0"}, {"FIntFRMMinGrassDistance", "0"}}},
        {"Extreme Performance", "Lowest detail and a short view distance: far things may not show. Textures stay.",
         {{"FIntDebugForceMSAASamples", "1"}, {"DFFlagDebugPauseVoxelizer", "true"}, {"DFIntDebugFRMQualityLevelOverride", "1"},
          {"FIntFRMMaxGrassDistance", "0"}, {"FIntFRMMinGrassDistance", "0"},
          {"DFIntCSGLevelOfDetailSwitchingDistance", "0"}, {"DFIntCSGLevelOfDetailSwitchingDistanceL12", "0"},
          {"DFIntCSGLevelOfDetailSwitchingDistanceL23", "0"}, {"DFIntCSGLevelOfDetailSwitchingDistanceL34", "0"}}},
        {"Blurry", "Extreme Performance with the lowest texture quality, so surfaces look blurry.",
         {{"DFFlagTextureQualityOverrideEnabled", "true"}, {"DFIntTextureQualityOverride", "0"}, {"FIntDebugForceMSAASamples", "1"}, {"DFFlagDebugPauseVoxelizer", "true"}, {"DFIntDebugFRMQualityLevelOverride", "1"},
          {"FIntFRMMaxGrassDistance", "0"}, {"FIntFRMMinGrassDistance", "0"},
          {"DFIntCSGLevelOfDetailSwitchingDistance", "0"}, {"DFIntCSGLevelOfDetailSwitchingDistanceL12", "0"},
          {"DFIntCSGLevelOfDetailSwitchingDistanceL23", "0"}, {"DFIntCSGLevelOfDetailSwitchingDistanceL34", "0"}}},
        {"High Quality", "Smooth edges, best textures, far detail.",
         {{"FIntDebugForceMSAASamples", "4"}, {"DFFlagTextureQualityOverrideEnabled", "true"}, {"DFIntTextureQualityOverride", "3"},
          {"DFIntDebugFRMQualityLevelOverride", "21"}}},
    };
    return list;
}

const std::vector<FlagSetting> &flagSettings() {
    static const std::vector<FlagSetting> list = [] {
        auto numbered = [](const char *flag, std::vector<std::pair<const char *, const char *>> values) {
            std::vector<FlagOption> out{{"Automatic", {}}};
            for (auto &[title, value] : values) out.push_back({title, {{flag, value}}});
            return out;
        };
        auto onOff = [](Flags on) { return std::vector<FlagOption>{{"Off", {}}, {"On", on}}; };
        const std::string far = "DFIntCSGLevelOfDetailSwitchingDistance";
        std::vector<FlagOption> texture{{"Automatic", {}}}, level{{"Automatic", {}}};
        for (auto &[title, value] : std::vector<std::pair<const char *, const char *>>{{"Lowest (blurry)", "0"}, {"Low", "1"}, {"Medium", "2"}, {"Highest", "3"}})
            texture.push_back({title, {{"DFFlagTextureQualityOverrideEnabled", "true"}, {"DFIntTextureQualityOverride", value}}});
        for (int i = 1; i <= 21; i++)
            level.push_back({"Level " + std::to_string(i) + (i == 1 ? " (lowest)" : i == 21 ? " (highest)" : ""), {{"DFIntDebugFRMQualityLevelOverride", std::to_string(i)}}});
        return std::vector<FlagSetting>{
            {"Rendering", "Antialiasing quality (MSAA)", "Smooths jagged edges. Higher costs frames.", false, {"FIntDebugForceMSAASamples"},
             numbered("FIntDebugForceMSAASamples", {{"1x (off)", "1"}, {"2x", "2"}, {"4x", "4"}, {"8x", "8"}})},
            {"Rendering", "Texture quality", "How sharp surfaces look, whatever the graphics level is.", false,
             {"DFFlagTextureQualityOverrideEnabled", "DFIntTextureQualityOverride"}, texture},
            {"Rendering", "Graphics quality level", "Locks Roblox's graphics level. Low levels also shorten how far you can see.", false,
             {"DFIntDebugFRMQualityLevelOverride"}, level},
            {"Rendering", "Rendering mode", "What Roblox draws with. Leave it on Automatic unless something looks broken.", false,
             {"FFlagDebugGraphicsPreferVulkan", "FFlagDebugGraphicsPreferOpenGL"},
             {{"Automatic", {}}, {"Vulkan", {{"FFlagDebugGraphicsPreferVulkan", "true"}}}, {"OpenGL", {{"FFlagDebugGraphicsPreferOpenGL", "true"}}}}},
            {"Rendering", "Pause light updates", "Faster, but lights and shadows can look wrong.", true, {"DFFlagDebugPauseVoxelizer"}, onOff({{"DFFlagDebugPauseVoxelizer", "true"}})},
            {"Rendering", "Ignore display scaling", "Keeps Roblox at full sharpness on a scaled screen.", true, {"DFFlagDisableDPIScale"}, onOff({{"DFFlagDisableDPIScale", "true"}})},
            {"Rendering", "Grey sky", "Replaces every sky with plain grey, your custom sky too.", true, {"FFlagDebugSkyGray"}, onOff({{"FFlagDebugSkyGray", "true"}})},
            {"Geometry", "Low detail shapes", "Built shapes switch to their simple version right away.", true, {far, far + "L12", far + "L23", far + "L34"},
             onOff({{far, "0"}, {far + "L12", "0"}, {far + "L23", "0"}, {far + "L34", "0"}})},
            {"Geometry", "Remove grass", "Hides the grass on terrain.", true, {"FIntFRMMaxGrassDistance", "FIntFRMMinGrassDistance"},
             onOff({{"FIntFRMMaxGrassDistance", "0"}, {"FIntFRMMinGrassDistance", "0"}})},
        };
    }();
    return list;
}

int chosen(const FlagSetting &setting, const Flags &flags) {
    Flags mine;
    for (auto &n : setting.names)
        if (auto it = flags.find(n); it != flags.end()) mine.insert(*it);
    for (size_t i = 0; i < setting.options.size(); i++)
        if (setting.options[i].flags == mine) return int(i);
    return -1;
}

void choose(const FlagSetting &setting, size_t option, Flags &flags) {
    for (auto &n : setting.names) flags.erase(n);
    for (auto &f : setting.options.at(option).flags) flags.insert(f);
}

std::string blockedReason(const std::string &name) {
    // Families of flags used to cheat: moving through walls, desync, flying.
    static const struct { const char *part, *why; } kBlocked[] = {
        {"Physics", "changes physics, which people use to cheat"},
        {"SimRadius", "changes physics, which people use to cheat"},
        {"WorldStep", "changes physics, which people use to cheat"},
        {"NonSolidFloor", "lets players through floors"},
        {"Humanoid", "changes how characters move"},
        {"Freefall", "changes how characters move"},
        {"HipHeight", "changes how characters move"},
        {"Raknet", "changes network traffic, which people use to desync"},
        {"RakNet", "changes network traffic, which people use to desync"},
        {"SenderRate", "changes network traffic, which people use to desync"},
        {"Bandwidth", "changes network traffic, which people use to desync"},
        {"NetworkOwner", "changes network traffic, which people use to desync"},
        {"Replicat", "changes network traffic, which people use to desync"},
        {"InterpolationDelay", "changes network traffic, which people use to desync"},
        {"Hitreg", "changes how hits are counted"},
    };
    if (findFlag(name)) return "";
    for (auto &b : kBlocked)
        if (name.find(b.part) != std::string::npos) return b.why;
    return "";
}

FlagState flagState(const std::string &name) {
    if (findFlag(name)) return FlagState::Works;
    return blockedReason(name).empty() ? FlagState::Ignored : FlagState::Blocked;
}

bool checkFlag(const std::string &name, const std::string &value, std::string &error) {
    if (name.empty() || name.size() > 120 ||
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos) {
        error = "That isn't a FastFlag name.";
        return false;
    }
    std::string why = blockedReason(name);
    if (!why.empty()) {
        error = "Chablis doesn't set " + name + ": it " + why + ".";
        return false;
    }
    bool plain = true;
    for (unsigned char c : value) plain = plain && c >= 32 && c < 127;
    if (value.empty() || value.size() > 200 || !plain) {
        error = name + " needs a plain value.";
        return false;
    }
    const FlagInfo *f = findFlag(name);
    if (!f) return true;
    if (f->isSwitch) {
        if (value == "true" || value == "false") return true;
        error = name + " must be true or false.";
        return false;
    }
    bool number = value.size() < 9 && value.find_first_not_of("0123456789") == std::string::npos;
    int n = number ? std::atoi(value.c_str()) : -1;
    if (number && n >= f->lo && n <= f->hi) return true;
    error = name + " must be a number from " + std::to_string(f->lo) + " to " + std::to_string(f->hi) + ".";
    return false;
}
