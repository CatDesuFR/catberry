#include "app.h"

#include "audio.h"
#include "font.h"
#include "sound_library.h"
#include "../src/fetch.h"
#include "../src/launch.h"
#include "../src/build_slots.h"
#include "../src/packs.h"
#include "../src/process.h"
#include "../src/share.h"
#include "../src/preset.h"
#include "../src/place_sounds.h"
#include "../src/sky.h"
#include "../src/sky_library.h"
#include "../src/texture_library.h"
#include "../src/theme.h"
#include "../src/assets.h"
#include "../src/flagsets.h"
#include "../src/privategate.h"
#include "../src/accounts.h"
#include "../src/roblox_api.h"
#include "../src/roblox_session.h"
#include "stb_image.h"
#include "build-stamp.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <future>
#include <initializer_list>
#include <map>
#include <memory>

namespace {
using Clock = std::chrono::steady_clock;
enum Page { Launcher, Saves, Games, Mods, Engine, Global, Sounds, Textures, Appearance, Share, About,
#ifdef CHABLIS_PRIVATE
            Private
#endif
};
#ifdef CHABLIS_PRIVATE
constexpr int kPageCount = Private + 1;
#else
constexpr int kPageCount = About + 1;
#endif
const char *kPages[kPageCount] = {"Launcher", "Saves", "Games", "Mods", "Engine", "Global", "Sounds", "Textures", "Appearance", "Share", "About"
#ifdef CHABLIS_PRIVATE
                                  , "Private"
#endif
};
const char *kPageAbout[kPageCount] = {
    "Review launch changes or restore Sober.",
    "Save the current setup, pick one, and launch it.",
    "Look up Roblox games and users by id, vote, and see friends in game.",
    "Change the default sky and browse community packs.",
    "Tune Roblox graphics with presets and custom FastFlags.",
    "Set the frame rate cap Roblox uses across games.",
    "Preview audio and set up sounds for Roblox places you edit.",
    "Find Studio textures, Sober overlay controls, and the Roblox Avatar Editor.",
    "Choose a built-in theme or load your own CSS.",
    "Export a settings string or review changes before importing one.",
    "Find version details, project links, and restore options.",
#ifdef CHABLIS_PRIVATE
    "Enter your key for the licensed skies and extras in this build.",
#endif
};

Paths g_paths;
Settings g_saved, g_edit;
Theme g_theme;
std::string g_themeName;
float g_scale = 1;
bool g_minimized = false;

// Local sign-in: the launcher shows a login page until someone signs in.
std::string g_user;
char g_loginName[64] = {};
char g_loginPass[128] = {};
char g_loginPass2[128] = {};
bool g_loginRegister = false;  // false = sign in, true = create account
std::string g_loginError;
bool g_guest = false;          // using Chablis without an account
Page g_page = Launcher;

std::string g_toast;
bool g_toastBad = false;
Clock::time_point g_toastUntil;
void muted(const std::string &text);

// Work that would stall the window runs on its own thread; results come back here.
const char *kOops = "Something went wrong. Try again.";
struct Status { bool installed = false, running = false, runningKnown = false; };
struct LaunchDone { LaunchResult result = LaunchResult::Failed; std::string message = kOops; };
struct PackList { bool ok = false; std::vector<Pack> packs; std::string note; };
struct PackRules { bool ok = false; Pack pack; std::vector<Rule> rules; std::vector<std::string> notes; std::string error = kOops; };
struct SkyDone { std::string sky, error = kOops; };
enum class PresetPick { None, Import, Export };
struct Picked {
    std::string path;
    bool sky = false, sound = false;
    std::string asset, error;
    PresetPick preset = PresetPick::None;
    std::vector<LocalSky> localSkies;
    std::string localSky, localSkyMessage;
    Image texturePreview, softerTexture;
    bool chosenTexture = false;
};
struct PresetDone {
    std::shared_ptr<UniversalPreset> preview;
    bool ok = false;
    std::string sky, message = kOops;
};
struct SlotDone {
    std::string id;
    bool ok = false;
    bool saved = false;
    bool applied = false;
    bool useConfig = false;
    std::shared_ptr<BuildSlot> build;
    std::string sky, message = kOops;
};
struct SoundDone { bool ok = false; std::string error = kOops; };
std::future<Status> g_statusJob;
std::future<LaunchDone> g_launchJob;
std::future<PackList> g_listJob;
std::future<PackRules> g_rulesJob;
std::future<SkyDone> g_skyJob;
std::future<Picked> g_pickJob;
std::future<PresetDone> g_presetJob;
std::shared_ptr<UniversalPreset> g_presetPreview;
std::future<SlotDone> g_slotJob;
std::vector<BuildMeta> g_builds;
std::string g_buildId;            // the open build; empty for a new one
char g_buildName[81] = {};
char g_buildGame[65] = {};
std::string g_buildSound, g_buildPlace;
std::shared_ptr<BuildSlot> g_launchBuild;
std::string g_launchBuildId;      // id behind g_launchBuild, for Load for editing
char g_saveSearch[64] = {};
char g_renameBuf[81] = {};
std::string g_renameId;           // the save being renamed in the popup
bool g_presetApplying = false;
std::future<SoundDone> g_soundJob;
std::future<int> g_fleasionJob;
Status g_status;
bool g_statusKnown = false;
Clock::time_point g_statusNext;
PackList g_list;
bool g_listAsked = false;
PackRules g_open;
bool g_packOpen = false;
int g_fleasion = -1;  // -1 unknown, 0 blocked, 1 looks fine

char g_search[80] = "", g_flagText[16384] = "", g_setName[41] = "";
FlagSets g_flagSets;
bool g_flagSetsRead = false;
std::vector<AssetReplacement> g_repl;
std::string g_replError;
bool g_replRead = false;
std::vector<fs::path> g_soundNames;
std::string g_soundListError;
bool g_soundsRead = false;
char g_soundSearch[64] = {};
char g_soundRenameBuf[128] = {};
std::string g_soundRenameFrom;
PlaceSounds g_placeSounds;
int g_placeChoice = -1;
char g_placeName[256] = "", g_placeId[128] = "", g_hitAssetId[128] = "";
char g_shootAssetId[128] = "", g_reloadAssetId[128] = "", g_equipAssetId[128] = "";
char g_killAssetId[128] = "";
std::string g_placeError;
bool g_placesRead = false, g_placesReady = false;
std::string g_setToDelete;
std::string g_import(kMaxString + 1, '\0');
std::vector<Change> g_changes;
std::vector<std::string> g_importNotes;
std::string g_importError;
std::map<std::string, ImTextureID> g_pictures;
struct SkyPreview {
    std::array<Image, 6> faces;
    std::string source, error;
};
std::future<SkyPreview> g_previewJob;
SkyPreview g_preview;
std::string g_librarySky;
std::vector<LocalSky> g_localSkies;
std::string g_localSkyError;
char g_skySearch[64] = {};
ImTextureID g_previewTexture = 0;
fs::path g_textureFolder, g_selectedTexture;
std::vector<fs::path> g_bundledTextures, g_chosenTextures;
std::string g_textureFolderNote;
bool g_textureFolderRead = false, g_softTexturePreview = false;
ImTextureID g_localTexture = 0, g_softerTexture = 0;
ImVec2 g_localTextureSize{};
float g_skyYaw = 0, g_skyPitch = 0;

template <class T> bool busy(const std::future<T> &f) { return f.valid(); }
template <class T> bool take(std::future<T> &f, T &out) {
    if (!f.valid() || f.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    out = f.get();
    return true;
}

// Runs `work` on its own thread. If it fails badly, the result says so instead of ending Chablis.
template <class F> auto job(F work) -> std::future<decltype(work())> {
    return std::async(std::launch::async, [work]() mutable {
        try { return work(); } catch (const std::exception &) { return decltype(work())(); }
    });
}

float px(float v) { return std::round(v * g_scale); }
ImVec4 rgba(uint32_t c, float a = 1) {
    return {float(c >> 24 & 255) / 255, float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255 * a};
}
ImU32 col(uint32_t c, float a = 1) { return ImGui::ColorConvertFloat4ToU32(rgba(c, a)); }
ImVec4 blend(uint32_t a, uint32_t b, float t) {
    ImVec4 x = rgba(a), y = rgba(b);
    return {x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, 1};
}

void toast(const std::string &text, bool bad = false) {
    g_toast = text;
    g_toastBad = bad;
    g_toastUntil = Clock::now() + std::chrono::seconds(bad ? 9 : 5);
}

void useTheme(const std::string &name) {
    std::string error;
    g_themeName = name;
    if (!loadThemeByName(name, g_theme, error)) {
        toast(error, true);
        g_theme = Theme{};
    }
    auto &st = ImGui::GetStyle();
    st = ImGuiStyle();
    st.WindowPadding = {16, 13};
    st.FramePadding = {13, 8};
    st.ItemSpacing = {10, 7};
    st.WindowRounding = st.ChildRounding = st.PopupRounding = g_theme.radius;
    st.FrameRounding = st.GrabRounding = std::min(g_theme.radius, 9.f);
    st.WindowBorderSize = 0;
    st.ChildBorderSize = st.FrameBorderSize = 1;
    st.ScrollbarSize = 11;
    auto *c = st.Colors;
    c[ImGuiCol_Text] = rgba(g_theme.text);
    c[ImGuiCol_TextDisabled] = rgba(g_theme.muted);
    c[ImGuiCol_WindowBg] = rgba(g_theme.background);
    c[ImGuiCol_PopupBg] = rgba(g_theme.card);
    c[ImGuiCol_ChildBg] = {0, 0, 0, 0};
    c[ImGuiCol_Border] = rgba(g_theme.border);
    c[ImGuiCol_Button] = c[ImGuiCol_FrameBg] = blend(g_theme.card, g_theme.border, .45f);
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_FrameBgHovered] = blend(g_theme.card, g_theme.border, .8f);
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_FrameBgActive] = rgba(g_theme.border);
    c[ImGuiCol_Header] = rgba(g_theme.accent, .30f);
    c[ImGuiCol_HeaderHovered] = rgba(g_theme.accent, .18f);
    c[ImGuiCol_HeaderActive] = rgba(g_theme.accent, .40f);
    c[ImGuiCol_Tab] = c[ImGuiCol_Button];
    c[ImGuiCol_TabHovered] = c[ImGuiCol_ButtonHovered];
    c[ImGuiCol_TabSelected] = blend(g_theme.card, g_theme.accent, .35f);
    c[ImGuiCol_TabSelectedOverline] = rgba(g_theme.accent);
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive] = rgba(g_theme.accent);
    c[ImGuiCol_Separator] = rgba(g_theme.border);
    c[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
    c[ImGuiCol_ScrollbarGrab] = rgba(g_theme.muted, .35f);
    c[ImGuiCol_ScrollbarGrabHovered] = rgba(g_theme.muted, .55f);
    c[ImGuiCol_ScrollbarGrabActive] = rgba(g_theme.muted, .7f);
    c[ImGuiCol_NavCursor] = rgba(g_theme.accent);
    c[ImGuiCol_TextSelectedBg] = rgba(g_theme.accent, .35f);
    c[ImGuiCol_ModalWindowDimBg] = {.1f, .1f, .05f, .45f};
    st.ScaleAllSizes(g_scale);
    st.FontSizeBase = g_theme.fontSize;
    st.FontScaleDpi = g_scale;
}

// ---- small pieces ----
void big(const char *text, float size) {
    ImGui::PushFont(nullptr, size);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
}
void muted(const std::string &text) {
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(g_theme.muted));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}
void coloured(uint32_t c, const std::string &text) {
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(c));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}
bool primary(const char *text, ImVec2 size = {0, 0}) {
    ImGui::PushStyleColor(ImGuiCol_Button, rgba(g_theme.accent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, blend(g_theme.accent, 0xFFFFFFFF, .14f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, blend(g_theme.accent, 0x000000FF, .10f));
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(g_theme.accentText));
    bool hit = ImGui::Button(text, size);
    ImGui::PopStyleColor(4);
    return hit;
}
void beginCard(const char *id) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(g_theme.card));
    ImGui::BeginChild(id, {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                      ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
}
void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleColor();
}
// Moves to where a control of this width ends at the right edge.
void rightSide(float width) { ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - width - ImGui::GetStyle().WindowPadding.x)); }

bool toggle(const char *id, bool *on) {
    ImVec2 size{px(46), px(26)}, at = ImGui::GetCursorScreenPos();
    bool hit = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
    if (hit) *on = !*on;
    auto *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + size.x, at.y + size.y}, *on ? col(g_theme.accent) : col(g_theme.muted, .45f), size.y / 2);
    float r = size.y / 2 - px(3);
    d->AddCircleFilled({*on ? at.x + size.x - size.y / 2 : at.x + size.y / 2, at.y + size.y / 2}, r, col(0xFFFFFFFF), 24);
    if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)
        d->AddRect({at.x - px(2), at.y - px(2)}, {at.x + size.x + px(2), at.y + size.y + px(2)}, col(g_theme.text), size.y / 2);
    return hit;
}
void drawLogo(ImVec2 at, float size) {
    static ImTextureID tex = [] {
        std::string bytes;
        int w, h, n;
        ImTextureID t = 0;
        if (!readFile(assetFile("logo.png"), bytes, 4 << 20)) return t;
        if (unsigned char *four = stbi_load_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()), int(bytes.size()), &w, &h, &n, 4)) {
            t = platformTexture(four, w, h);
            stbi_image_free(four);
        }
        return t;
    }();
    if (tex) ImGui::GetWindowDrawList()->AddImage(tex, at, {at.x + size, at.y + size});
}

// A tick box with an outline you can see while it is empty.
bool tick(const char *label, bool *on) {
    ImGui::PushStyleColor(ImGuiCol_Border, rgba(g_theme.muted));
    bool hit = ImGui::Checkbox(label, on);
    ImGui::PopStyleColor();
    return hit;
}

// Small line icons for navigation and page headers.
enum Icon { IPlay, IPicture, ISliders, IGlobe, ISpeaker, IDrop, ILink, IInfo };
void icon(Icon which, ImVec2 at, float s, ImU32 c) {
    auto *d = ImGui::GetWindowDrawList();
    float t = std::max(1.4f, s * .085f);
    auto P = [&](float x, float y) { return ImVec2{at.x + x * s, at.y + y * s}; };
    auto line = [&](float x0, float y0, float x1, float y1) { d->AddLine(P(x0, y0), P(x1, y1), c, t); };
    switch (which) {
    case IPlay: d->AddTriangleFilled(P(.24f, .14f), P(.88f, .5f), P(.24f, .86f), c); break;
    case IPicture:
        d->AddRect(P(.08f, .16f), P(.92f, .84f), c, s * .1f, 0, t);
        d->AddCircleFilled(P(.32f, .38f), s * .08f, c);
        d->PathLineTo(P(.12f, .76f)); d->PathLineTo(P(.42f, .55f)); d->PathLineTo(P(.56f, .66f)); d->PathLineTo(P(.70f, .46f)); d->PathLineTo(P(.88f, .68f));
        d->PathStroke(c, 0, t);
        break;
    case ISliders:
        for (int i = 0; i < 3; i++) {
            float y = .22f + .28f * float(i), x = i == 1 ? .66f : .34f;
            line(.08f, y, .92f, y);
            d->AddCircleFilled(P(x, y), s * .11f, c);
        }
        break;
    case IGlobe:
        d->AddCircle(P(.5f, .5f), s * .41f, c, 28, t);
        d->AddEllipse(P(.5f, .5f), {s * .18f, s * .41f}, c, 0, 24, t);
        line(.09f, .5f, .91f, .5f);
        break;
    case ISpeaker:
        d->PathLineTo(P(.08f, .37f)); d->PathLineTo(P(.27f, .37f)); d->PathLineTo(P(.5f, .17f)); d->PathLineTo(P(.5f, .83f)); d->PathLineTo(P(.27f, .63f)); d->PathLineTo(P(.08f, .63f));
        d->PathFillConcave(c);
        for (float q : {.17f, .33f}) { d->PathArcTo(P(.55f, .5f), s * q, -.85f, .85f, 12); d->PathStroke(c, 0, t); }
        break;
    case IDrop:
        d->PathArcTo(P(.5f, .6f), s * .29f, -.5f, 3.64f, 24);
        d->PathLineTo(P(.5f, .08f));
        d->PathStroke(c, ImDrawFlags_Closed, t);
        break;
    case ILink:
        line(.26f, .5f, .74f, .24f); line(.26f, .5f, .74f, .76f);
        for (ImVec2 q : {P(.24f, .5f), P(.76f, .22f), P(.76f, .78f)}) d->AddCircleFilled(q, s * .14f, c);
        break;
    case IInfo:
        d->AddCircle(P(.5f, .5f), s * .41f, c, 28, t);
        d->AddCircleFilled(P(.5f, .31f), s * .055f, c);
        line(.5f, .45f, .5f, .72f);
        break;
    }
}

// One setting: a card with its name and what it does on the left, and room for
// a control `width` wide on the right. Call endRow() after the control.
void beginRow(const char *id, const std::string &title, const std::string &about, float width) {
    beginCard(id);
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - width - px(36));
    ImGui::TextWrapped("%s", title.c_str());
    if (!about.empty()) {
        ImGui::PushFont(nullptr, g_theme.fontSize - 2);
        muted(about);
        ImGui::PopFont();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    float h = ImGui::GetItemRectSize().y;
    rightSide(width);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(0.f, (h - ImGui::GetFrameHeight()) / 2));
    ImGui::SetNextItemWidth(width);
}
void endRow() { endCard(); }
void section(const char *title) {
    ImGui::Dummy({0, px(4)});
    big(title, g_theme.fontSize + 1);
}

ImTextureID uploadPicture(const Image &image) {
    std::vector<unsigned char> rgba;
    rgba.reserve(size_t(image.w) * image.h * 4);
    for (size_t i = 0; i < image.rgb.size(); i += 3) {
        const auto alpha = image.alpha.empty() ? uint8_t(255) : image.alpha[i / 3];
        rgba.insert(rgba.end(), {image.rgb[i], image.rgb[i + 1], image.rgb[i + 2], alpha});
    }
    return platformTexture(rgba.data(), image.w, image.h);
}

ImTextureID picture(const fs::path &file, int w, int h) {
    auto key = file.string();
    auto it = g_pictures.find(key);
    if (it != g_pictures.end()) return it->second;
    ImTextureID tex = 0;
    std::string bytes;
    Image im;
    if (readFile(file, bytes, 60u << 20) && loadImage(bytes, im)) {
        // The middle part, in the shape asked for.
        int cw = std::max(1, std::min(im.w, im.h * w / h)), ch = std::max(1, std::min(im.h, im.w * h / w)), x0 = (im.w - cw) / 2, y0 = (im.h - ch) / 3;
        Image cut{cw, ch, {}};
        for (int y = 0; y < ch; y++)
            cut.rgb.insert(cut.rgb.end(), im.rgb.begin() + (size_t(y + y0) * size_t(im.w) + size_t(x0)) * 3, im.rgb.begin() + (size_t(y + y0) * size_t(im.w) + size_t(x0 + cw)) * 3);
        cut = resize(cut, w, h);
        tex = uploadPicture(cut);
    }
    return g_pictures[key] = tex;
}

fs::path skySource(const std::string &sky) {
#ifdef CHABLIS_PRIVATE
    if (const auto *entry = findPrivateSky(sky)) return privateSkyFolder(*entry);
#endif
    if (sky.rfind("image:", 0) == 0) return sky.substr(6);
    if (sky.rfind("folder:", 0) == 0) return sky.substr(7);
    for (const auto &builtin : builtinSkies())
        if (sky == "builtin:" + builtin.id) return builtin.folder;
    return {};
}

fs::path skyFace(const std::string &sky) {
    auto source = skySource(sky);
    std::error_code ec;
    if (!fs::is_directory(source, ec)) return source;
    std::array<fs::path, 6> faces;
    std::string error;
    return skyFaceFiles(source, faces, error) ? faces[0] : fs::path{};
}

void openOutside(const std::string &what) {
    std::thread([what] { captureOutputQuiet({"xdg-open", what}); }).detach();
}

std::string chooseFile(const std::string &command) {
    std::string path;
    if (!captureOutput({"sh", "-c", command + " 2>/dev/null"}, path)) return {};
    while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) path.pop_back();
    return path;
}

constexpr char kPicturePicker[] =
    "if command -v kdialog >/dev/null; then kdialog --getopenfilename \"$HOME\" 'Images (*.png *.jpg *.jpeg *.PNG *.JPG *.JPEG)'; "
    "else zenity --file-selection --title='Choose a PNG or JPEG' --file-filter='Images | *.png *.jpg *.jpeg *.PNG *.JPG *.JPEG'; fi";

void pickFile(bool sky) {
    if (busy(g_pickJob)) return;
    g_pickJob = job([sky] {
        Picked p;
        p.sky = sky;
        const char *cmd = sky
            ? kPicturePicker
            : "if command -v kdialog >/dev/null; then kdialog --getopenfilename \"$HOME\" 'Themes (*.css)'; else zenity --file-selection; fi";
        p.path = chooseFile(cmd);
        return p;
    });
}

void pickLocalSkies(bool batch) {
    if (busy(g_pickJob)) return;
    g_pickJob = job([batch, paths = g_paths] {
        Picked p;
        if (!captureOutputQuiet({"sh", "-c", "command -v kdialog || command -v zenity"})) {
            p.error = "KDialog or Zenity is required to choose a sky folder.";
            return p;
        }
        const auto folder = chooseFile(batch
            ? "if command -v kdialog >/dev/null; then kdialog --title 'Choose a folder containing sky folders' --getexistingdirectory \"$HOME\"; else zenity --file-selection --directory --title='Choose a folder containing sky folders'; fi"
            : "if command -v kdialog >/dev/null; then kdialog --title 'Choose a folder with six sky images' --getexistingdirectory \"$HOME\"; else zenity --file-selection --directory --title='Choose a folder with six sky images'; fi");
        if (!folder.empty() && !registerLocalSkies(paths, folder, batch, p.localSkies, p.localSky, p.localSkyMessage))
            p.error = p.localSkyMessage;
        return p;
    });
}

void pickAsset(const std::string &apkPath) {
    if (busy(g_pickJob)) return;
    g_pickJob = job([apkPath] {
        Picked p;
        p.asset = apkPath;
        std::string cmd = "if command -v kdialog >/dev/null; then kdialog --getopenfilename \"$HOME\" 'PNG images (*.png)'; else zenity --file-selection; fi";
        p.path = chooseFile(cmd);
        return p;
    });
}

// An empty path opens the dialog. Listed files use the same decoder.
void pickLocalTexture(fs::path file = {}, bool bundled = false) {
    if (busy(g_pickJob)) return;
    g_pickJob = job([file, bundled] {
        Picked picked;
        picked.chosenTexture = file.empty();
        auto source = file;
        if (picked.chosenTexture) {
            if (!captureOutputQuiet({"sh", "-c", "command -v kdialog || command -v zenity"})) {
                picked.error = "KDialog or Zenity is required to choose a local image.";
                return picked;
            }
            const auto path = chooseFile(kPicturePicker);
            if (path.empty()) return picked;
            std::error_code ec;
            source = fs::absolute(path, ec);
            if (ec) {
                picked.error = "Couldn't resolve the selected image path.";
                return picked;
            }
        }
        try {
            if (textures::readPicture(source, picked.texturePreview, picked.error, true, bundled)) {
                picked.softerTexture = textures::downsample(picked.texturePreview, 64);
                picked.path = source.string();
            }
        } catch (const std::exception &) {
            picked.error = "Couldn't prepare a preview of the selected image.";
        }
        return picked;
    });
}

void pickPreset(PresetPick action) {
    g_pickJob = job([action] {
        Picked picked;
        picked.preset = action;
        if (!captureOutputQuiet({"sh", "-c", "command -v kdialog || command -v zenity"})) {
            picked.error = "Install KDialog or Zenity to choose a preset file.";
            return picked;
        }
        const char *command = action == PresetPick::Export
            ? "if command -v kdialog >/dev/null; then kdialog --getsavefilename \"$HOME/look.chablis-preset\"; "
              "else zenity --file-selection --save --filename=\"$HOME/look.chablis-preset\"; fi"
            : "if command -v kdialog >/dev/null; then kdialog --getopenfilename \"$HOME\"; "
              "else zenity --file-selection --title='Open Universal Preset'; fi";
        if (!captureOutput({"sh", "-c", std::string(command) + " 2>/dev/null"}, picked.path)) picked.path.clear();
        while (!picked.path.empty() && (picked.path.back() == '\n' || picked.path.back() == '\r')) picked.path.pop_back();
        return picked;
    });
}

void pickSound() {
    if (busy(g_pickJob) || busy(g_soundJob)) return;
    g_pickJob = job([] {
        Picked p;
        p.sound = true;
        if (!captureOutputQuiet({"sh", "-c", "command -v kdialog || command -v zenity"})) {
            p.error = "Install KDialog or Zenity to choose an audio file.";
            return p;
        }
        const char *cmd =
            "if command -v kdialog >/dev/null; then "
            "kdialog --getopenfilename \"$HOME\" 'Audio (*.wav *.mp3 *.flac *.WAV *.MP3 *.FLAC)'; "
            "else zenity --file-selection --title='Import sound' "
            "--file-filter='Audio | *.wav *.mp3 *.flac *.WAV *.MP3 *.FLAC' --file-filter='All files | *'; fi";
        if (!captureOutput({"sh", "-c", std::string(cmd) + " 2>/dev/null"}, p.path)) p.path.clear();
        while (!p.path.empty() && (p.path.back() == '\n' || p.path.back() == '\r')) p.path.pop_back();
        return p;
    });
}

bool sameSettings(const Settings &a, const Settings &b) {
    return a.fps == b.fps && a.flags == b.flags && a.sky == b.sky && a.theme == b.theme && a.packs == b.packs && a.closeOnLeave == b.closeOnLeave &&
           a.unlicensed == b.unlicensed;
}
bool save() {
    if (!saveSettings(g_paths, g_edit)) { toast("Couldn't write to " + g_paths.data.string(), true); return false; }
    g_saved = g_edit;
    return true;
}
// Quietly persist unsaved edits to the current profile. Used before switching
// accounts and on exit so changes aren't lost without an explicit Save.
void autosave() {
    if (sameSettings(g_edit, g_saved)) return;
    if (saveSettings(g_paths, g_edit)) g_saved = g_edit;
}
void startLaunch(std::shared_ptr<BuildSlot> build = {}, std::string joinUri = {}) {
    if (busy(g_launchJob)) return;
    g_launchJob = job([s = g_saved, build = std::move(build), joinUri = std::move(joinUri)] {
        LaunchDone d;
        d.message.clear();
        d.result = launch(g_paths, s, d.message, build ? &build->look : nullptr, joinUri);
        return d;
    });
}

// ---- pages ----
bool switchCard(const char *title, const char *about, bool *on) {
    beginRow(title, title, about, px(46));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - px(26)) / 2);
    bool hit = toggle("##on", on);
    endRow();
    return hit;
}

bool changingAssets() {
    return busy(g_launchJob) || busy(g_pickJob) || busy(g_skyJob) || busy(g_slotJob) || busy(g_presetJob);
}

std::string skyTitle(const std::string &sky) {
    if (sky.empty()) return "Roblox default";
    for (const auto &builtin : builtinSkies())
        if (sky == "builtin:" + builtin.id) return builtin.title;
#ifdef CHABLIS_PRIVATE
    if (const auto *entry = findPrivateSky(sky)) return entry->title;
#endif
    for (const auto &local : g_localSkies)
        if (sky == local.choice()) return local.name;
    return "Custom sky";
}

#ifdef CHABLIS_PRIVATE
const std::pair<const char *, const char *> kWorldCupSounds[] = {
    {"headshot_basketball_hard_hit.wav", "Basketball headshot"},
    {"body_hit_punch_quick.wav", "Punch body hit"},
};
#endif

std::string soundLabel(const std::string &sound) {
    if (sound.compare(0, 6, "local:") == 0) return sound.substr(6);
    if (const auto *entry = findBundledSound(sound)) return entry->title;
#ifdef CHABLIS_PRIVATE
    for (const auto &[id, title] : kWorldCupSounds)
        if (sound == std::string("private:") + id) return privateUnlocked(g_paths) ? title : "Private sound (locked)";
#endif
    return sound.empty() ? "None" : "Unavailable sound";
}

fs::path buildSoundFile(const std::string &sound) {
    if (sound.compare(0, 6, "local:") == 0) return librarySoundPath(g_paths, sound.substr(6));
    if (const auto *entry = findBundledSound(sound)) return assetFile(entry->asset);
#ifdef CHABLIS_PRIVATE
    if (sound.compare(0, 8, "private:") == 0 && privateUnlocked(g_paths))
        for (const auto &[id, title] : kWorldCupSounds)
            if (sound == std::string("private:") + id) {
                const auto folder = privateAssetFolder();
                if (!folder.empty()) return folder / "66mods-world-cup" / "sounds" / id;
            }
#endif
    return {};
}

void previewBuildSound(const std::string &sound) {
    const auto file = buildSoundFile(sound);
    if (file.empty() || !songPlay(file.string())) toast("Couldn't preview that sound. Check that the library copy and an audio device are available.", true);
}

void showSoundAndPlace(const std::string &sound, const std::string &place) {
    ImGui::TextWrapped("Sound reference: %s", soundLabel(sound).c_str());
    if (!sound.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Play")) previewBuildSound(sound);
        ImGui::SameLine();
        if (ImGui::SmallButton("Stop")) songStop();
    }
    if (!place.empty()) {
        PlaceSounds places;
        std::string error;
        if (loadPlaceSounds(g_paths, places, error)) {
            const auto found = std::find_if(places.begin(), places.end(), [&](const auto &p) { return p.placeId == place; });
            if (found != places.end()) {
                ImGui::TextWrapped("Studio place: %s (%s)", found->name.c_str(), place.c_str());
                return;
            }
        }
        ImGui::Text("Studio place ID: %s", place.c_str());
    }
}

void refreshBuilds() { g_builds = listBuilds(g_paths); }

void openBuildForReview(const std::string &id, bool useConfig = false) {
    g_slotJob = job([id, useConfig] {
        SlotDone result;
        result.id = id;
        result.useConfig = useConfig;
        result.build = std::make_shared<BuildSlot>();
        result.ok = readBuild(g_paths, id, *result.build, result.message);
        if (!result.ok && result.message.empty()) result.message = "That build is no longer there.";
        return result;
    });
}

void saveSelectedBuild() {
    BuildSlot build;
    build.name = g_buildName;
    build.sound = g_buildSound;
    build.placeId = g_buildPlace;
    build.game = g_buildGame;
    build.config = g_edit;
    g_slotJob = job([build = std::move(build), id = g_buildId, sky = g_edit.sky]() mutable {
        SlotDone result;
        result.saved = true;
        result.ok = saveBuild(g_paths, id, build, sky, result.message);
        result.id = id;
        result.build = std::make_shared<BuildSlot>(build);
        if (result.ok) result.message = "Saved " + build.name + ".";
        return result;
    });
}

void readTextures() {
    if (g_replRead) return;
    g_replError.clear();
    loadReplacements(g_paths, g_repl, g_replError);
    g_replRead = true;
}

void pageSaves() {
    beginCard("saves");
    ImGui::TextUnformatted("Saves");
    muted("A save captures your current graphics, sky, overlay textures and sound. Pick one to make it active, then launch. Saves are shared across accounts.");

    ImGui::BeginDisabled(changingAssets());
    ImGui::SetNextItemWidth(px(260));
    ImGui::InputTextWithHint("##save-name", "Name this save", g_buildName, sizeof g_buildName);
    ImGui::SameLine();
    const bool full = (int)g_builds.size() >= kMaxBuilds;
    ImGui::BeginDisabled(full || g_buildName[0] == 0);
    if (ImGui::Button("Save current config")) {
        g_buildId.clear();            // a save is always a new entry
        g_buildGame[0] = 0;
        g_buildPlace.clear();
        saveSelectedBuild();          // captures g_edit + the current look + g_buildSound
        g_buildName[0] = 0;
    }
    ImGui::EndDisabled();
    if (full) coloured(g_theme.warning, "You can keep at most 100 saves — delete one first.");

    ImGui::Separator();
    if (g_builds.empty())
        muted("No saves yet. Set up a sky in Mods, overlay textures in Textures, and a sound in Sounds, then save your current setup above.");
    else {
        if (g_builds.size() > 6) {
            ImGui::SetNextItemWidth(px(240));
            ImGui::InputTextWithHint("##save-search", "Search saves", g_saveSearch, sizeof g_saveSearch);
        }
        auto low = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); }); return s; };
        const std::string want = low(g_saveSearch);
        std::string toUse, toDelete, toRename;
        ImGui::BeginChild("saves-list", ImVec2(0, px(220)), true);
        for (const auto &meta : g_builds) {
            if (!want.empty() && low(meta.name).find(want) == std::string::npos) continue;
            ImGui::PushID(meta.id.c_str());
            ImGui::TextUnformatted(meta.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("(%d FPS \u00b7 %s)", meta.config.fps, skyTitle(meta.config.sky).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Use")) toUse = meta.id;
            ImGui::SameLine();
            if (ImGui::SmallButton("Rename")) { toRename = meta.id; std::snprintf(g_renameBuf, sizeof g_renameBuf, "%s", meta.name.c_str()); }
            ImGui::SameLine();
            if (ImGui::SmallButton("Delete")) toDelete = meta.id;
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (!toUse.empty()) openBuildForReview(toUse, true);   // load config into active, then Review launch
        if (!toRename.empty()) { g_renameId = toRename; ImGui::OpenPopup("Rename save"); }
        if (!toDelete.empty()) {
            std::string err;
            if (deleteBuild(g_paths, toDelete, err)) {
                if (g_buildId == toDelete) { g_buildId.clear(); g_buildName[0] = 0; }
                refreshBuilds();
            } else toast(err.empty() ? "Couldn't delete that save." : err, true);
        }
    }
    if (ImGui::BeginPopupModal("Rename save", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("New name", g_renameBuf, sizeof g_renameBuf);
        if (ImGui::Button("Rename")) {
            std::string err;
            if (renameBuild(g_paths, g_renameId, g_renameBuf, err)) { refreshBuilds(); ImGui::CloseCurrentPopup(); }
            else toast(err.empty() ? "Couldn't rename that save." : err, true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::TextUnformatted("Current setup");
    ImGui::TextWrapped("Sky: %s", skyTitle(g_edit.sky).c_str());
    readTextures();
    if (!g_replError.empty()) coloured(g_theme.warning, g_replError);
    for (const auto &target : replaceableAssets())
        if (std::any_of(g_repl.begin(), g_repl.end(), [&](const auto &r) { return target.apkPath == r.apkPath; }))
            ImGui::BulletText("%s", target.title.c_str());
    ImGui::Text("%d FPS \u00b7 %zu FastFlags \u00b7 Theme %s", g_edit.fps, g_edit.flags.size(), g_themeName.c_str());
    showSoundAndPlace(g_buildSound, g_buildPlace);
    if (!g_buildSound.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear sound")) g_buildSound.clear();
    }
    if (ImGui::Button("Sky and texture library")) g_page = Mods;
    ImGui::SameLine();
    if (ImGui::Button("Sound library")) g_page = Sounds;
    endCard();
}

void pageLauncher() {
    beginCard("sober");
    ImGui::TextUnformatted("Sober");
    if (!g_statusKnown) muted("Checking...");
    else if (!g_status.installed) {
        coloured(g_theme.warning, "Not installed. Chablis uses Sober to run Roblox on Linux.");
        if (ImGui::Button("Get Sober")) openOutside("https://sober.vinegarhq.org/");
    } else if (!g_status.runningKnown) coloured(g_theme.warning, "Installed. Chablis couldn't check whether Roblox is open.");
    else coloured(g_theme.good, g_status.running ? "Installed. Roblox is open." : "Installed and ready.");
    endCard();
    beginCard("launch-settings");
    ImGui::TextUnformatted("Launch settings");
    std::string sky = skyTitle(g_edit.sky);
    if (ImGui::BeginTable("summary", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX)) {
        ImGui::TableNextColumn();
        muted("Frame rate cap");
        ImGui::Text("%d FPS", g_edit.fps);
        ImGui::TableNextColumn();
        muted("Sky");
        ImGui::TextWrapped("%s", sky.c_str());
        ImGui::TableNextColumn();
        muted("FastFlags");
        ImGui::Text("%zu", g_edit.flags.size());
        ImGui::EndTable();
    }
    endCard();
    switchCard("Close on leave", "Close Roblox when you leave a game, instead of showing Roblox's home page.", &g_edit.closeOnLeave);
    beginCard("restore-session");
    ImGui::TextUnformatted("Stop and restore");
    muted("Close Roblox in its own window, then restore Sober's original sky, textures, FastFlags and frame rate cap. Saved build slots stay available.");
    ImGui::BeginDisabled(changingAssets());
    if (ImGui::Button("Review restore")) ImGui::OpenPopup("Restore Sober");
    if (ImGui::BeginPopupModal("Restore Sober", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Restore the Sober changes tracked by Chablis? Launching a build later can apply them again.");
        if (ImGui::Button("Restore originals")) {
            std::string message;
            const bool ok = undoAll(g_paths, message);
            g_replRead = false;
            toast(message, !ok);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    endCard();
}

void skyTile(const std::string &sky, const std::string &title, float w,
             bool browse = false) {
    bool chosen = (browse ? g_librarySky : g_edit.sky) == sky;
    float h = std::round(w * .56f);
    ImGui::PushID(sky.c_str());
    ImGui::BeginGroup();
    ImVec2 at = ImGui::GetCursorScreenPos(), to{at.x + w, at.y + h};
    if (ImGui::InvisibleButton("pick", {w, h}, ImGuiButtonFlags_EnableNav)) {
        if (browse) g_librarySky = sky;
        else g_edit.sky = sky;
    }
    bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
    auto *d = ImGui::GetWindowDrawList();
    float r = std::min(g_theme.radius, 10.f) * g_scale;
    ImTextureID tex = sky.empty() ? 0 : picture(skyFace(sky), 320, 180);
    if (tex) d->AddImageRounded(tex, at, to, {0, 0}, {1, 1}, IM_COL32_WHITE, r);
    else {
        d->AddRectFilled(at, to, col(g_theme.border), r);
        const char *t = sky.empty() ? "Roblox" : "No preview";
        ImVec2 ts = ImGui::CalcTextSize(t);
        d->AddText({at.x + (w - ts.x) / 2, at.y + (h - ts.y) / 2}, col(g_theme.text), t);
    }
    if (chosen || hot) d->AddRect(at, to, chosen ? col(g_theme.accent) : col(g_theme.muted, .6f), r, 0, px(chosen ? 3 : 2));
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(chosen ? g_theme.text : g_theme.muted));
    std::string suffix;
    if (g_saved.sky == sky) suffix += "  (active)";
    if (g_edit.sky == sky && g_edit.sky != g_saved.sky) suffix += "  (in build)";
    ImGui::TextUnformatted((title + suffix).c_str());
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    ImGui::PopID();
}

// Project a camera ray onto the same face axes used by faceFromPanorama.
void updateSkyPreviewTexture() {
    constexpr int width = 384, height = 216;
    std::vector<unsigned char> pixels(width * height * 4, 255);
    const float cy = std::cos(g_skyYaw), sy = std::sin(g_skyYaw);
    const float cp = std::cos(g_skyPitch), sp = std::sin(g_skyPitch);
    for (int row = 0; row < height; ++row) {
        const float vertical = float(height - 2 * row - 1) / width;
        for (int column = 0; column < width; ++column) {
            const float horizontal = float(2 * column + 1 - width) / width;
            const float forward = cp - vertical * sp;
            const float x = horizontal * cy + forward * sy;
            const float y = vertical * cp + sp;
            const float z = forward * cy - horizontal * sy;
            const float ax = std::abs(x), ay = std::abs(y), az = std::abs(z);
            int face;
            float u, v, depth;
            if (az >= ax && az >= ay) {
                face = z >= 0 ? 0 : 1;
                u = z >= 0 ? x : -x; v = y; depth = az;
            } else if (ax >= ay) {
                face = x >= 0 ? 2 : 3;
                u = x >= 0 ? -z : z; v = y; depth = ax;
            } else {
                face = y >= 0 ? 4 : 5;
                u = z; v = y >= 0 ? x : -x; depth = ay;
            }
            const auto &image = g_preview.faces[face];
            const int ix = std::clamp(int((u / depth + 1) * image.w / 2), 0, image.w - 1);
            const int iy = std::clamp(int((1 - v / depth) * image.h / 2), 0, image.h - 1);
            const auto from = image.rgb.begin() + (iy * image.w + ix) * 3;
            std::copy_n(from, 3, pixels.begin() + (row * width + column) * 4);
        }
    }
    if (g_previewTexture) platformFreeTexture(g_previewTexture);
    g_previewTexture = platformTexture(pixels.data(), width, height);
}

void skyLibraryPreview(const std::string &sky) {
    const auto source = skySource(sky).string();
    if (source.empty()) {
        muted("Roblox default sky");
        return;
    }
    if (g_preview.source != source) {
        if (!busy(g_previewJob)) g_previewJob = job([source] {
            SkyPreview preview;
            preview.source = source;
            if (loadFaces(source, preview.faces, preview.error))
                for (auto &face : preview.faces) face = resize(face, 384, 384);
            return preview;
        });
        muted("Loading preview…");
        return;
    }
    if (!g_preview.error.empty()) {
        muted(g_preview.error);
        return;
    }
    muted("Drag the preview to look around.");
    ImGui::SameLine();
    bool redraw = ImGui::SmallButton("Reset view");
    if (redraw) g_skyYaw = g_skyPitch = 0;
    const auto at = ImGui::GetCursorScreenPos();
    const float width = std::min(px(480), ImGui::GetContentRegionAvail().x);
    const float height = width * .5625f;
    ImGui::InvisibleButton("sky-look", {width, height});
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0)) {
        const auto delta = ImGui::GetIO().MouseDelta;
        g_skyYaw = std::remainder(g_skyYaw - delta.x * .008f, 6.2831853f);
        g_skyPitch = std::clamp(g_skyPitch + delta.y * .008f, -1.55f, 1.55f);
        redraw = true;
    }
    if (redraw || !g_previewTexture) updateSkyPreviewTexture();
    if (g_previewTexture)
        ImGui::GetWindowDrawList()->AddImage(g_previewTexture, at, {at.x + width, at.y + height});
}

void askList() {
    g_listAsked = true;
    g_listJob = job([] {
        PackList l;
        l.ok = listPacks(g_paths, l.packs, l.note);
        return l;
    });
}

void pageMods() {
    beginCard("restore-assets");
    muted("Restore the sky and textures Chablis changed, and clear the saved sky choice.");
    ImGui::BeginDisabled(busy(g_launchJob) || busy(g_pickJob) || busy(g_skyJob));
    if (ImGui::Button("Restore All Assets")) {
        std::string message;
        bool skyCleared = false;
        bool ok = restoreAllAssets(g_paths, message, &skyCleared);
        if (skyCleared) {
            g_saved.sky.clear();
            g_edit.sky.clear();
        }
        g_replRead = false;
        toast(message, !ok);
    }
    ImGui::EndDisabled();
    endCard();

    beginCard("sky");
    ImGui::TextUnformatted("Sky");
    muted("Shows in games that use Roblox's default sky. Games with their own sky, like RIVALS, keep it.");
#ifdef CHABLIS_PRIVATE
    ImGui::BeginDisabled(changingAssets());
    if (ImGui::Button("Restore Sky")) {
        std::string message;
        bool skyCleared = false;
        const bool ok = restoreSky(g_paths, message, &skyCleared);
        if (skyCleared) {
            g_saved.sky.clear();
            g_edit.sky.clear();
            g_librarySky.clear();
        }
        toast(message, !ok);
    }
    ImGui::EndDisabled();
#else
    ImGui::TextWrapped("For sky removal, contact myanmardinveceu on Discord.");
#endif
    std::vector<std::pair<std::string, std::string>> tiles = {{"", "Roblox's own"}};
    for (auto &b : builtinSkies()) tiles.push_back({"builtin:" + b.id, b.title});
    for (const auto &local : g_localSkies) tiles.push_back({local.choice(), local.name});
    if ((g_edit.sky.rfind("folder:", 0) == 0 || g_edit.sky.rfind("image:", 0) == 0) &&
        std::none_of(tiles.begin(), tiles.end(), [](const auto &tile) { return tile.first == g_edit.sky; }))
        tiles.push_back({g_edit.sky, "Current custom sky"});
    if (tiles.size() > 8) {
        ImGui::SetNextItemWidth(px(240));
        ImGui::InputTextWithHint("##sky-search", "Search skies", g_skySearch, sizeof g_skySearch);
    }
    auto lowSky = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); }); return s; };
    const std::string wantSky = lowSky(g_skySearch);
    std::vector<std::pair<std::string, std::string>> shownTiles;
    for (auto &t : tiles)
        if (wantSky.empty() || lowSky(t.second).find(wantSky) != std::string::npos) shownTiles.push_back(t);
    float gap = ImGui::GetStyle().ItemSpacing.x, w = std::floor((ImGui::GetContentRegionAvail().x - gap * 3) / 4);
    for (size_t i = 0; i < shownTiles.size(); i++) {
        if (i % 4) ImGui::SameLine();
        skyTile(shownTiles[i].first, shownTiles[i].second, w, true);
    }
    if (shownTiles.empty()) muted("No skies match.");
    if (ImGui::Button("Add selected sky to My Build")) {
        g_edit.sky = g_librarySky;
        toast("Added " + skyTitle(g_edit.sky) + " to My Build.");
    }
    if (ImGui::CollapsingHeader("Look around the selected sky")) skyLibraryPreview(g_librarySky);
    ImGui::BeginDisabled(busy(g_pickJob));
    if (ImGui::Button("Register sky folder...")) pickLocalSkies(false);
    ImGui::SameLine();
    if (ImGui::Button("Register a group of skies...")) pickLocalSkies(true);
    ImGui::SameLine();
    if (ImGui::Button("Use a panorama...")) pickFile(true);
    if (std::any_of(g_localSkies.begin(), g_localSkies.end(),
                    [](const LocalSky &sky) { return sky.choice() == g_librarySky; })) {
        if (ImGui::Button("Remove selected library entry")) {
            std::string message;
            const bool ok = unregisterLocalSky(g_paths, g_librarySky, g_localSkies, message);
            if (ok) {
                g_librarySky.clear();
                g_localSkyError.clear();
            }
            toast(message, !ok);
        }
        muted("Removing an entry keeps its images and existing build choices.");
    }
    ImGui::EndDisabled();
    if (!g_localSkyError.empty()) coloured(g_theme.warning, g_localSkyError);
    for (auto &c : conflicts(g_edit)) if (c.find("sky") != std::string::npos) coloured(g_theme.warning, c);
    endCard();

    beginCard("packs");
    ImGui::TextUnformatted("Community packs");
    muted("From Fleasion's public gallery. Chablis downloads a pack from its creator's page when you open it.");
    if (!g_listAsked && ImGui::Button("Load community gallery")) askList();
    if (busy(g_listJob)) muted("Loading the gallery...");
    if (!g_list.note.empty()) {
        coloured(g_theme.warning, g_list.note);
        if (!g_list.ok && !busy(g_listJob) && ImGui::Button("Try again")) askList();
    }
    if (g_list.ok) {
        ImGui::SetNextItemWidth(px(260));
        ImGui::InputTextWithHint("##search", "Search by name, game or kind", g_search, sizeof g_search);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        tick("Show packs with no stated licence", &g_edit.unlicensed);
        auto low = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); }); return s; };
        std::string want = low(g_search);
        int shown = 0, hidden = 0;
        for (auto &p : g_list.packs) {
            std::string kinds;
            for (auto &k : p.kinds) kinds += (kinds.empty() ? "" : ", ") + k;
            if (!want.empty() && low(p.title + " " + p.game + " " + kinds + " " + p.creator).find(want) == std::string::npos) continue;
            if (p.license.empty() && !p.builtIn && !g_edit.unlicensed) { hidden++; continue; }
            if (shown++) ImGui::Separator();
            ImGui::PushID(p.id.c_str());
            ImGui::BeginGroup();
            ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - px(130));
            ImGui::TextWrapped("%s", p.title.c_str());
            muted(p.game + "  |  " + kinds + "  |  by " + (p.creator.empty() ? "unknown" : p.creator) + "  |  " +
                  (p.builtIn ? "Inside Fleasion" : p.license.empty() ? "No stated licence" : p.license + " (as its creator says)"));
            if (!p.about.empty()) muted(p.about);
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
            rightSide(px(84));
            if (ImGui::Button("Open", {px(84), 0}) && !busy(g_rulesJob)) {
                g_open = {};
                g_open.pack = p;
                g_packOpen = true;
                g_rulesJob = job([p] {
                    PackRules r;
                    r.pack = p;
                    r.ok = fetchRules(p, r.rules, r.notes, r.error);
                    return r;
                });
            }
            ImGui::PopID();
        }
        if (!shown) muted("No packs match.");
        if (hidden) muted(std::to_string(hidden) + (hidden == 1 ? " pack is" : " packs are") + " hidden because the creator didn't state a licence.");
    }
    endCard();
}

void packWindow() {
    if (g_packOpen) { ImGui::OpenPopup("Pack"); g_packOpen = false; }
    ImVec2 view = ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowPos({view.x / 2, view.y / 2}, ImGuiCond_Always, {.5f, .5f});
    ImGui::SetNextWindowSize({std::min(px(680), view.x * .92f), std::min(px(560), view.y * .9f)});
    if (!ImGui::BeginPopupModal("Pack", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) return;
    big(g_open.pack.title.c_str(), 24);
    muted("By " + (g_open.pack.creator.empty() ? std::string("an unknown creator") : g_open.pack.creator) + ". " +
          (g_open.pack.builtIn ? "" : g_open.pack.license.empty() ? "No licence stated." : "Licence: " + g_open.pack.license + ", as its creator says."));
    float foot = ImGui::GetFrameHeightWithSpacing() + px(6);
    bool sky = hasSky(g_open.rules);
    ImGui::BeginChild("rules", {0, -foot});
    if (busy(g_rulesJob)) muted("Downloading from the creator's page...");
    else if (!g_open.ok) coloured(g_open.pack.builtIn ? g_theme.text : g_theme.bad, g_open.error);
    else {
        if (sky) coloured(g_theme.good, "This pack has a full sky, so Chablis can use it as your custom sky in games with Roblox's default sky.");
        coloured(g_theme.warning, "Needs Fleasion: everything else in this pack. Save it as a Fleasion config, then load it there.");
        for (auto &n : g_open.notes) muted(n);
        if (ImGui::SmallButton("Tick all")) for (auto &r : g_open.rules) r.ticked = true;
        ImGui::SameLine();
        if (ImGui::SmallButton("Untick all")) for (auto &r : g_open.rules) r.ticked = false;
        ImGuiListClipper clip;
        clip.Begin(int(g_open.rules.size()));
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) {
                ImGui::PushID(i);
                tick(g_open.rules[size_t(i)].name.c_str(), &g_open.rules[size_t(i)].ticked);
                ImGui::PopID();
            }
    }
    ImGui::EndChild();
    if (g_open.ok) {
        if (sky) {
            ImGui::BeginDisabled(busy(g_skyJob));
            if (primary(busy(g_skyJob) ? "Downloading..." : "Use its sky"))
                g_skyJob = job([p = g_open.pack, r = g_open.rules] { SkyDone d; d.sky = savePackSky(g_paths, p, r, d.error); return d; });
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        if (ImGui::Button("Save for Fleasion")) {
            fs::path out = g_paths.data / "fleasion" / (g_open.pack.id + ".json");
            std::string error;
            if (exportForFleasion(g_open.rules, out, error)) {
                if (std::find(g_edit.packs.begin(), g_edit.packs.end(), g_open.pack.id) == g_edit.packs.end()) g_edit.packs.push_back(g_open.pack.id);
                toast("Saved " + out.string());
            } else toast(error, true);
        }
        ImGui::SameLine();
    }
    if (!g_open.pack.source.empty()) {
        if (ImGui::Button("Creator's page")) openOutside(g_open.pack.source);
        ImGui::SameLine();
    }
    if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Typing or pasting flags, and saving and loading sets of them.
void addFlagPopup() {
    ImGui::SetNextWindowSize({px(560), 0});
    if (!ImGui::BeginPopupModal("Add a flag", nullptr, ImGuiWindowFlags_NoResize)) return;
    muted("Type one flag per line, like FIntDebugForceMSAASamples = 1, or paste a JSON list from another launcher such as Bloxstrap.");
    ImGui::InputTextMultiline("##flagtext", g_flagText, sizeof g_flagText, {-1, px(150)});
    if (ImGui::Button("Paste")) {
        const char *clip = ImGui::GetClipboardText();
        if (clip && std::strlen(clip) < sizeof g_flagText) std::snprintf(g_flagText, sizeof g_flagText, "%s", clip);
        else toast(clip ? "That is too long to be a list of flags." : "There is nothing to paste.", true);
    }
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - px(100) - px(160) - ImGui::GetStyle().ItemSpacing.x - ImGui::GetStyle().WindowPadding.x);
    if (ImGui::Button("Cancel", {px(100), 0})) { g_flagText[0] = 0; ImGui::CloseCurrentPopup(); }
    ImGui::SameLine();
    if (primary("Add these flags", {px(160), 0})) {
        Flags read;
        std::vector<std::string> notes;
        std::string error;
        if (readFlagText(g_flagText, read, notes, error)) {
            size_t ignored = 0;
            for (auto &[name, value] : read) { g_edit.flags[name] = value; if (!findFlag(name)) ++ignored; }
            std::string said = "Added " + std::to_string(read.size()) + (read.size() == 1 ? " flag." : " flags.");
            if (ignored) said += " Roblox ignores " + std::to_string(ignored) + ".";
            if (!notes.empty()) said += " Left out " + std::to_string(notes.size()) + ": " + notes[0];
            toast(said, !notes.empty());
            g_flagText[0] = 0;
            ImGui::CloseCurrentPopup();
        } else toast(error, true);
    }
    ImGui::EndPopup();
}

void customFlags() {
    section("All your FastFlags");
    beginCard("custom");
    muted("Everything the choices above set, plus any flag you add yourself. Roblox ignores flags that aren't on its list.");
    if (primary("Add or paste a flag")) ImGui::OpenPopup("Add a flag");
    ImGui::SameLine();
    ImGui::BeginDisabled(g_edit.flags.empty());
    if (ImGui::Button("Copy all")) { ImGui::SetClipboardText(flagsToJson(g_edit.flags).c_str()); toast("Copied " + std::to_string(g_edit.flags.size()) + " flags."); }
    ImGui::SameLine();
    if (ImGui::Button("Clear all")) g_edit.flags.clear();
    ImGui::EndDisabled();

    if (g_edit.flags.empty()) muted("No flags yet.");
    std::string gone;
    for (auto &[name, value] : g_edit.flags) {
        bool known = findFlag(name);
        ImGui::PushID(name.c_str());
        ImGui::Separator();
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - px(170));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, px(2)});
        ImGui::TextWrapped("%s = %s", name.c_str(), value.c_str());
        coloured(known ? g_theme.good : g_theme.warning, known ? "Roblox accepts this" : "Ignored by Roblox");
        ImGui::PopStyleVar();
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        rightSide(px(90));
        if (ImGui::Button("Remove", {px(90), 0})) gone = name;
        ImGui::PopID();
    }
    if (!gone.empty()) g_edit.flags.erase(gone);
    endCard();
    addFlagPopup();

    beginCard("sets");
    ImGui::TextUnformatted("Saved flag sets");
    muted("Keep the flags you have now under a name, and load them again later.");
    ImGui::SetNextItemWidth(px(300));
    bool enter = ImGui::InputTextWithHint("##setname", "Name, like Obby", g_setName, sizeof g_setName, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    std::string error;
    if (ImGui::Button(g_flagSets.count(g_setName) ? "Replace" : "Save current flags") || enter) {
        if (saveFlagSet(g_paths, g_setName, g_edit.flags, error)) {
            toast("Saved " + std::string(g_setName) + ".");
            g_setName[0] = 0;
            g_flagSetsRead = false;
        } else toast(error, true);
    }
    for (auto &[name, flags] : g_flagSets) {
        ImGui::PushID(name.c_str());
        ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", name.c_str());
        ImGui::SameLine();
        muted(std::to_string(flags.size()) + (flags.size() == 1 ? " flag" : " flags"));
        ImGui::SameLine();
        rightSide(px(80) * 2 + px(100) + px(20));
        if (ImGui::Button(g_edit.flags == flags ? "Loaded" : "Load", {px(80), 0})) {
            g_edit.flags = flags;
            toast("Loaded " + name + ". Press Save to keep it.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Copy", {px(80), 0})) { ImGui::SetClipboardText(flagsToJson(flags).c_str()); toast("Copied."); }
        ImGui::SameLine();
        if (ImGui::Button(g_setToDelete == name ? "Really?" : "Delete", {px(100), 0})) {
            if (g_setToDelete != name) g_setToDelete = name;
            else {
                g_setToDelete.clear();
                if (removeFlagSet(g_paths, name, error)) g_flagSetsRead = false;
                else toast(error, true);
            }
        }
        ImGui::PopID();
    }
    endCard();
}

void comboRow(const FlagSetting &set) {
    int now = chosen(set, g_edit.flags);
    std::string value = now < 0 ? "Custom" : set.options[size_t(now)].name;
    beginRow(set.title, set.title, set.about, px(210));
    if (ImGui::BeginCombo((std::string("##") + set.title).c_str(), value.c_str())) {
        for (size_t i = 0; i < set.options.size(); i++)
            if (ImGui::Selectable(set.options[i].name.c_str(), now == int(i))) choose(set, i, g_edit.flags);
        if (now < 0) ImGui::Selectable("Custom", true);
        ImGui::EndCombo();
    }
    endRow();
}

void pageEngine() {
    beginCard("notice");
    coloured(g_theme.warning, "Use FastFlags with care");
    muted("FastFlags are Roblox's own hidden switches. Chablis refuses flags people use to cheat. Changing flags is at your own risk: "
          "Roblox decides what is allowed, and can act on accounts.");
    endCard();
    for (auto &c : conflicts(g_edit)) coloured(g_theme.warning, c);

    if (!g_flagSetsRead) { g_flagSets = loadFlagSets(g_paths); g_flagSetsRead = true; }
    std::string now = "Custom";
    for (auto &[name, flags] : g_flagSets) if (g_edit.flags == flags) now = name;
    for (auto &p : presets()) if (g_edit.flags == p.flags) now = p.name;
    std::string about = "Your own mix of flags.";
    if (g_flagSets.count(now)) about = "One of your saved flag sets.";
    for (auto &p : presets()) if (now == p.name) about = p.about;
    beginRow("preset", "Preset", about, px(210));
    if (ImGui::BeginCombo("##preset", now.c_str())) {
        for (auto &p : presets()) {
            if (ImGui::Selectable(p.name, now == p.name)) g_edit.flags = p.flags;
            ImGui::SetItemTooltip("%s", p.about);
        }
        if (!g_flagSets.empty()) ImGui::SeparatorText("Saved");
        for (auto &[name, flags] : g_flagSets)
            if (ImGui::Selectable((name + "##saved").c_str(), now == name)) g_edit.flags = flags;
        ImGui::EndCombo();
    }
    endRow();

    const char *group = nullptr;
    for (auto &set : flagSettings()) {
        if (!group || std::string(group) != set.group) { section(set.group); group = set.group; }
        comboRow(set);
    }

    customFlags();
}

void pageGlobal() {
    beginCard("fps");
    ImGui::TextUnformatted("FPS Unlocker");
    muted("Chablis sets Roblox's frame rate cap through Sober at launch. Caps above " +
          std::to_string(kMaxFps) + " FPS are unsupported. Actual FPS can be lower.");
    ImGui::Spacing();
    std::string preview = "Custom";
    for (int cap : kFpsPresets)
        if (g_edit.fps == cap) preview = std::to_string(cap) + " FPS";
    if (ImGui::BeginCombo("Preset", preview.c_str())) {
        for (int cap : kFpsPresets) {
            bool selected = g_edit.fps == cap;
            if (ImGui::Selectable((std::to_string(cap) + " FPS").c_str(), selected)) g_edit.fps = cap;
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SliderInt("Custom cap", &g_edit.fps, kMinFps, kMaxFps, "%d FPS", ImGuiSliderFlags_AlwaysClamp);
    muted("Drag the slider or Ctrl-click it to type a whole number from " +
          std::to_string(kMinFps) + " to " + std::to_string(kMaxFps) + ".");
    if (ImGui::Button(("Reset to " + std::to_string(kMaxFps) + " FPS").c_str())) g_edit.fps = kMaxFps;
    endCard();
}

void selectPlaceSound(int index) {
    g_placeError.clear();
    g_placeChoice = index;
    PlaceSoundProfile profile = index < 0 ? PlaceSoundProfile{} : g_placeSounds[index];
    std::snprintf(g_placeName, sizeof g_placeName, "%s", profile.name.c_str());
    std::snprintf(g_placeId, sizeof g_placeId, "%s", profile.placeId.c_str());
    std::snprintf(g_hitAssetId, sizeof g_hitAssetId, "%s", profile.assetId.c_str());
    std::snprintf(g_shootAssetId, sizeof g_shootAssetId, "%s", profile.shootAssetId.c_str());
    std::snprintf(g_reloadAssetId, sizeof g_reloadAssetId, "%s", profile.reloadAssetId.c_str());
    std::snprintf(g_equipAssetId, sizeof g_equipAssetId, "%s", profile.equipAssetId.c_str());
    std::snprintf(g_killAssetId, sizeof g_killAssetId, "%s", profile.killAssetId.c_str());
}

void placeSoundProfiles() {
    beginCard("place-sounds");
    ImGui::TextUnformatted("Roblox Studio sound profiles");
    muted("For places you can edit. Upload audio you have permission to use, wait for approval and grant the experience access. Enter the Place ID and audio Asset IDs as digits.");
    if (!g_placesRead) {
        g_placesReady = loadPlaceSounds(g_paths, g_placeSounds, g_placeError);
        if (g_placesReady) selectPlaceSound(g_placeSounds.empty() ? -1 : 0);
        g_placesRead = true;
    }

    ImGui::BeginDisabled(!g_placesReady);
    const auto placeLabel = [](const PlaceSoundProfile &profile) {
        return profile.placeId + " - " + profile.name;
    };
    const auto label = g_placeChoice < 0 ? "New profile" : placeLabel(g_placeSounds[g_placeChoice]);
    if (ImGui::BeginCombo("Place profile", label.c_str())) {
        if (ImGui::Selectable("New profile", g_placeChoice < 0)) selectPlaceSound(-1);
        for (size_t i = 0; i < g_placeSounds.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(placeLabel(g_placeSounds[i]).c_str(), g_placeChoice == static_cast<int>(i)))
                selectPlaceSound(static_cast<int>(i));
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::InputText("Profile name", g_placeName, sizeof g_placeName);
    ImGui::InputText("Place ID", g_placeId, sizeof g_placeId);
    ImGui::InputText("Hit Asset ID", g_hitAssetId, sizeof g_hitAssetId);
    ImGui::InputText("Shoot Asset ID (optional)", g_shootAssetId, sizeof g_shootAssetId);
    ImGui::InputText("Reload Asset ID (optional)", g_reloadAssetId, sizeof g_reloadAssetId);
    ImGui::InputText("Equip Asset ID (optional)", g_equipAssetId, sizeof g_equipAssetId);
    ImGui::InputText("Kill Asset ID (optional)", g_killAssetId, sizeof g_killAssetId);
    if (ImGui::Button("Save profile")) {
        PlaceSoundProfile profile;
        if (makePlaceSoundProfile({g_placeName, g_placeId, g_hitAssetId, g_shootAssetId,
                                   g_reloadAssetId, g_equipAssetId, g_killAssetId}, profile, g_placeError)) {
            auto next = g_placeSounds;
            const int index = g_placeChoice < 0 ? static_cast<int>(next.size()) : g_placeChoice;
            if (g_placeChoice < 0) next.push_back(std::move(profile));
            else next[index] = std::move(profile);
            if (savePlaceSounds(g_paths, g_placeSounds, next, g_placeError)) {
                g_placeSounds = std::move(next);
                selectPlaceSound(index);
                toast("Place profile saved.");
            }
        }
    }
    if (g_placeChoice >= 0) {
        ImGui::SameLine();
        if (ImGui::Button("Link to My Build")) {
            g_buildPlace = g_placeSounds[g_placeChoice].placeId;
            toast("Linked the Studio place to My Build.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Remove profile")) {
            auto next = g_placeSounds;
            next.erase(next.begin() + g_placeChoice);
            if (savePlaceSounds(g_paths, g_placeSounds, next, g_placeError)) {
                g_placeSounds = std::move(next);
                selectPlaceSound(-1);
                toast("Place profile removed.");
            }
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Reload profiles")) g_placesRead = false;
    if (!g_placeError.empty()) coloured(g_theme.warning, g_placeError);

    ImGui::Separator();
    ImGui::BeginDisabled(!g_placesReady || g_placeSounds.empty());
    if (primary("Copy ModuleScript")) {
        PlaceSounds saved;
        std::string script;
        if (loadPlaceSounds(g_paths, saved, g_placeError) && makePlaceSoundModule(saved, script, g_placeError)) {
            ImGui::SetClipboardText(script.c_str());
            toast("Copied the ModuleScript for all saved places.");
        }
    }
    ImGui::EndDisabled();
    muted("Copy includes all saved profiles. In each place, paste into a ModuleScript named ChablisHitSounds in ServerScriptService.");
    muted("Call the module's function without an argument after a confirmed hit. Pass \"shoot\", \"reload\" or \"equip\" after the server accepts that action. Pass \"kill\" after the server confirms an elimination.");
    endCard();
}

void bundledSoundRows(const char *category) {
    const bool weaponCues = *category != '\0';
    if (!ImGui::BeginTable("bundled-sounds", weaponCues ? 4 : 3, ImGuiTableFlags_SizingFixedFit)) return;
    ImGui::TableSetupColumn("Sound", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Preview");
    if (weaponCues) ImGui::TableSetupColumn("Copy WAV path");
    ImGui::TableSetupColumn("Add to My Build");
    for (const auto &entry : bundledSoundCatalog()) {
        if (entry.category != category) continue;
        ImGui::PushID(entry.id.c_str());
        const std::string sound = "starter:" + entry.id;
        const auto file = assetFile(entry.asset);
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", entry.title.c_str());
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(file.empty());
        if (ImGui::SmallButton("Play")) previewBuildSound(sound);
        if (weaponCues) {
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Copy WAV path")) {
                ImGui::SetClipboardText(file.c_str());
                toast("Copied the WAV path.");
            }
        }
        ImGui::TableNextColumn();
        if (ImGui::SmallButton("Add to My Build")) {
            g_buildSound = sound;
            toast("Added the sound reference to My Build.");
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::EndTable();
}

void pageSounds() {
    beginCard("weapon-cues");
    ImGui::TextUnformatted("Weapon action cues");
    muted("Preview CC0 cues from Kenney. Copy a WAV path to upload the file for a place you can edit, then enter its Asset ID in a Studio profile.");
    if (ImGui::Button("Stop preview")) songStop();
    if (ImGui::BeginTabBar("cue-categories")) {
        for (const char *category : {"Fire", "Hit", "Reload", "Equip", "Kill"}) {
            if (!ImGui::BeginTabItem(category)) continue;
            bundledSoundRows(category);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    endCard();
    placeSoundProfiles();
    beginCard("sound-library");
    ImGui::TextUnformatted("My sounds");
    muted("Import WAV, MP3 or FLAC audio you own, up to 20 MiB and 2 minutes per file. Copies stay on this device and save automatically.");
    muted("To use a library sound in a place, upload your original in Studio and enter its audio Asset ID above.");
    ImGui::BeginDisabled(busy(g_pickJob) || busy(g_soundJob));
    if (ImGui::Button("Import sound...")) pickSound();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Stop preview")) songStop();
    if (busy(g_soundJob)) muted("Checking and importing audio...");

    if (!g_soundsRead) {
        g_soundNames = listSounds(g_paths, g_soundListError);
        g_soundsRead = true;
    }
    if (!g_soundListError.empty()) coloured(g_theme.warning, g_soundListError);
    else if (g_soundNames.empty()) muted("Your library is empty.");
    if (!g_soundNames.empty()) {
        muted("Remove copy deletes only the Chablis library copy.");
        if (g_soundNames.size() > 6) {
            ImGui::SetNextItemWidth(px(240));
            ImGui::InputTextWithHint("##sound-search", "Search sounds", g_soundSearch, sizeof g_soundSearch);
        }
    }
    auto lowSound = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); }); return s; };
    const std::string wantSound = lowSound(g_soundSearch);
    std::string toRenameSound;
    for (const auto &name : g_soundNames) {
        if (!wantSound.empty() && lowSound(name.string()).find(wantSound) == std::string::npos) continue;
        ImGui::PushID(name.string().c_str());
        ImGui::Separator();
        ImGui::TextWrapped("%s", name.string().c_str());
        std::error_code ec;
        const auto bytes = fs::file_size(librarySoundPath(g_paths, name), ec);
        if (!ec) {
            char sz[32];
            if (bytes >= (1u << 20)) std::snprintf(sz, sizeof sz, "%.1f MiB", bytes / 1048576.0);
            else std::snprintf(sz, sizeof sz, "%.0f KiB", bytes / 1024.0);
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", sz);
        }
        if (ImGui::Button("Preview")) {
            const auto file = librarySoundPath(g_paths, name);
            if (file.empty() || !songPlay(file.string())) toast("Couldn't preview that sound. Check that the library copy and an audio device are available.", true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Use for save")) {
            g_buildSound = "local:" + name.string();
            toast("This sound will be included when you save your current config.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Rename")) toRenameSound = name.string();
        ImGui::SameLine();
        if (ImGui::Button("Remove copy")) {
            songStop(librarySoundPath(g_paths, name).string());
            if (removeSound(g_paths, name)) toast("Removed the Chablis copy.");
            else toast("Couldn't remove the Chablis copy.", true);
            g_soundsRead = false;
        }
        ImGui::PopID();
    }
    if (!toRenameSound.empty()) {
        g_soundRenameFrom = toRenameSound;
        std::snprintf(g_soundRenameBuf, sizeof g_soundRenameBuf, "%s", toRenameSound.c_str());
        ImGui::OpenPopup("Rename sound");
    }
    if (ImGui::BeginPopupModal("Rename sound", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        muted("Keep the .wav, .mp3 or .flac extension.");
        ImGui::InputText("New filename", g_soundRenameBuf, sizeof g_soundRenameBuf);
        if (ImGui::Button("Rename")) {
            std::string err;
            if (renameSound(g_paths, g_soundRenameFrom, g_soundRenameBuf, err)) { g_soundsRead = false; ImGui::CloseCurrentPopup(); }
            else toast(err.empty() ? "Couldn't rename that sound." : err, true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    endCard();

    beginCard("fleasion");
    ImGui::TextUnformatted("Fleasion community packs");
    ImGui::BeginDisabled(busy(g_fleasionJob));
    if (ImGui::Button("Check Fleasion status"))
        g_fleasionJob = job([] {
            TempDir tmp;
            fs::path f = fs::path(tmp.path()) / "readme";
            std::string text;
            if (!packFetch("https://raw.githubusercontent.com/fleasion/Fleasion/HEAD/README.md", f, 4 << 20) || !readFile(f, text)) return 2;
            return text.find("currently does not work") == std::string::npos ? 1 : 0;
        });
    ImGui::EndDisabled();
    if (busy(g_fleasionJob)) muted("Checking whether it works...");
    else if (g_fleasion == 0) coloured(g_theme.warning, "Not working right now: its makers say Roblox has blocked it. You can still save packs for later.");
    else if (g_fleasion == 1) coloured(g_theme.good, "Its makers no longer say it is blocked.");
    else if (g_fleasion == 2) muted("Couldn't check whether it works. Look on its page.");
    if (ImGui::Button("Open Fleasion's page")) openOutside("https://github.com/fleasion/Fleasion");
    ImGui::SameLine();
    if (ImGui::Button("Open my saved packs")) {
        std::error_code ec;
        fs::create_directories(g_paths.data / "fleasion", ec);
        openOutside((g_paths.data / "fleasion").string());
    }
    endCard();
    beginCard("starter");
    ImGui::TextUnformatted("Starter sounds");
    muted("Preview sounds and add a reference to My Build. For in-game use, set up a Studio profile.");
    bundledSoundRows("");
    if (ImGui::Button("Stop preview")) songStop();
    endCard();
}

void clearLocalTexture() {
    if (g_localTexture) platformFreeTexture(g_localTexture);
    if (g_softerTexture) platformFreeTexture(g_softerTexture);
    g_localTexture = g_softerTexture = 0;
    g_selectedTexture.clear();
}

void refreshLocalTextures() {
    g_textureFolderRead = true;
    g_bundledTextures = textures::bundledFiles(g_textureFolder, g_textureFolderNote);
    const auto containsSelected = [](const auto &files) {
        return std::find(files.begin(), files.end(), g_selectedTexture) != files.end();
    };
    if (containsSelected(g_bundledTextures)) {
        const auto file = g_selectedTexture;
        clearLocalTexture();
        pickLocalTexture(file, true);
    } else if (!containsSelected(g_chosenTextures)) {
        clearLocalTexture();
        if (!g_bundledTextures.empty()) pickLocalTexture(g_bundledTextures.front(), true);
    }
}

void pageLocalTextures() {
    if (!g_textureFolderRead && !busy(g_pickJob)) refreshLocalTextures();
    beginCard("local-textures");
    ImGui::TextUnformatted("Local texture library");
    muted("Preview a PNG or JPEG and copy its original path to import into Roblox Studio. Softer preview affects only this view.");
    ImGui::BeginDisabled(busy(g_pickJob) || g_chosenTextures.size() >= textures::maxEntries);
    if (ImGui::Button("Choose PNG or JPEG...")) pickLocalTexture();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(busy(g_pickJob));
    if (ImGui::Button("Refresh folder")) refreshLocalTextures();
    ImGui::EndDisabled();
    if (g_chosenTextures.size() >= textures::maxEntries)
        muted("Remove a chosen image to make room for another.");
    if (!g_textureFolderNote.empty()) coloured(g_theme.warning, g_textureFolderNote);

    if (g_bundledTextures.empty() && g_chosenTextures.empty()) {
        muted("Choose an image or place PNG and JPEG files directly in local-textures beside Chablis.");
    } else {
        ImGui::SetNextItemWidth(-FLT_MIN);
        const auto label = g_selectedTexture.empty() ? "Select an image" : g_selectedTexture.filename().string();
        ImGui::BeginDisabled(busy(g_pickJob));
        if (ImGui::BeginCombo("##local-texture", label.c_str(), ImGuiComboFlags_HeightLarge)) {
            const auto entries = [](const auto &files, bool bundled) {
                for (const auto &file : files) {
                    ImGui::PushID(file.c_str());
                    const bool selected = file == g_selectedTexture;
                    const std::string label = file.filename().string() + "###local-image";
                    if (ImGui::Selectable(label.c_str(), selected)) pickLocalTexture(file, bundled);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", file.c_str());
                    if (selected) ImGui::SetItemDefaultFocus();
                    ImGui::PopID();
                }
            };
            entries(g_bundledTextures, true);
            entries(g_chosenTextures, false);
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
    }

    if (!g_localTexture) {
        if (busy(g_pickJob)) muted("Waiting for the file chooser or image preview.");
    } else {
        ImGui::Checkbox("Softer preview", &g_softTexturePreview);
        const float width = std::min(ImGui::GetContentRegionAvail().x, px(420));
        const float scale = std::min(width / g_localTextureSize.x, px(236) / g_localTextureSize.y);
        const ImVec2 size{std::max(1.f, std::round(g_localTextureSize.x * scale)),
                          std::max(1.f, std::round(g_localTextureSize.y * scale))};
        const auto pos = ImGui::GetCursorScreenPos();
        auto *draw = ImGui::GetWindowDrawList();
        const float tile = px(16);
        for (int y = 0; y * tile < size.y; ++y)
            for (int x = 0; x * tile < size.x; ++x)
                draw->AddRectFilled({pos.x + x * tile, pos.y + y * tile},
                                    {pos.x + std::min(size.x, (x + 1) * tile), pos.y + std::min(size.y, (y + 1) * tile)},
                                    (x + y) % 2 ? IM_COL32(210, 210, 210, 255) : IM_COL32(239, 239, 239, 255));
        ImGui::Image(g_softTexturePreview ? g_softerTexture : g_localTexture, size);
        ImGui::TextDisabled("%g \u00d7 %g px", g_localTextureSize.x, g_localTextureSize.y);
        ImGui::BeginDisabled(busy(g_pickJob));
        if (ImGui::Button("Copy original image path")) {
            ImGui::SetClipboardText(g_selectedTexture.c_str());
            toast("Copied the original image path.");
        }
        const auto chosen = std::find(g_chosenTextures.begin(), g_chosenTextures.end(), g_selectedTexture);
        if (chosen != g_chosenTextures.end()) {
            ImGui::SameLine();
            if (ImGui::Button("Remove from list")) {
                g_chosenTextures.erase(chosen);
                clearLocalTexture();
            }
        }
        ImGui::EndDisabled();
    }
    endCard();
}

void pageTextures() {
    pageLocalTextures();
    beginCard("textures");
    ImGui::TextUnformatted("Sober overlay: Custom textures");
    muted("Replace Roblox’s mouse cursors, gamepad pointer or loading spinner with a PNG. The overlay applies the next time Roblox starts.");
    readTextures();
    if (!g_replError.empty()) coloured(g_theme.warning, g_replError);
    auto sourceFor = [](const std::string &apkPath) -> const std::string * {
        for (auto &r : g_repl)
            if (r.apkPath == apkPath) return &r.source;
        return nullptr;
    };
    for (auto &t : replaceableAssets()) {
        ImGui::PushID(t.id.c_str());
        ImGui::Separator();
        const std::string *src = sourceFor(t.apkPath);
        ImGui::BeginGroup();
        ImGui::TextUnformatted(t.title.c_str());
        ImGui::PushFont(nullptr, g_theme.fontSize - 2);
        if (src) coloured(g_theme.good, "Using " + fs::path(*src).filename().string());
        else muted(t.about);
        ImGui::PopFont();
        if (src) if (ImTextureID thumb = picture(fs::path(*src), 48, 48)) ImGui::Image(thumb, {px(40), px(40)});
        ImGui::EndGroup();
        rightSide(src ? px(180) : px(96));
        if (ImGui::Button(src ? "Change..." : "Replace...", {px(96), 0})) pickAsset(t.apkPath);
        if (src) {
            ImGui::SameLine();
            if (ImGui::Button("Reset", {px(76), 0})) {
                std::string error;
                if (removeReplacementSafely(g_paths, t.apkPath, error)) {
                    toast("Back to Roblox's own texture.");
                    g_replRead = false;
                } else toast(error, true);
            }
        }
        ImGui::PopID();
    }
    // Anything replaced that isn't one of the named textures above.
    for (auto &r : g_repl) {
        if (findAsset(r.apkPath)) continue;  // findAsset is by id; paths never match, so list every extra below
        bool curated = false;
        for (auto &t : replaceableAssets())
            if (t.apkPath == r.apkPath) { curated = true; break; }
        if (curated) continue;
        ImGui::PushID(r.apkPath.c_str());
        ImGui::Separator();
        ImGui::BeginGroup();
        ImGui::TextUnformatted(r.apkPath.c_str());
        ImGui::PushFont(nullptr, g_theme.fontSize - 2);
        coloured(g_theme.good, "Using " + fs::path(r.source).filename().string());
        ImGui::PopFont();
        if (ImTextureID thumb = picture(fs::path(r.source), 48, 48)) ImGui::Image(thumb, {px(40), px(40)});
        ImGui::EndGroup();
        rightSide(px(76));
        if (ImGui::Button("Reset", {px(76), 0})) {
            std::string error;
            if (removeReplacementSafely(g_paths, r.apkPath, error)) {
                toast("Texture reset.");
                g_replRead = false;
            } else toast(error, true);
        }
        ImGui::PopID();
    }
    endCard();

    beginCard("studio-textures");
    ImGui::TextUnformatted("Studio textures");
    muted("For experiences you can edit. Copy a local CC0 image path, then import it in Studio and use it on a floor or wall.");
    const auto texture = [](const char *title, const char *asset) {
        ImGui::PushID(asset);
        ImGui::BeginGroup();
        ImGui::TextUnformatted(title);
        const auto file = assetFile(asset);
        if (const auto preview = file.empty() ? 0 : picture(file, 160, 160))
            ImGui::Image(preview, {px(140), px(140)});
        else
            muted("Preview unavailable");
        ImGui::BeginDisabled(file.empty());
        if (ImGui::Button("Copy JPG path")) {
            ImGui::SetClipboardText(file.c_str());
            toast("Copied the texture path.");
        }
        ImGui::EndDisabled();
        ImGui::EndGroup();
        ImGui::PopID();
    };
    const float previewTop = ImGui::GetCursorPosY();
    texture("Concrete floor", "studio/concrete_floor_02.jpg");
    ImGui::SameLine();
    ImGui::SetCursorPosY(previewTop);
    texture("Concrete wall", "studio/concrete_wall_001.jpg");
    endCard();

    beginCard("roblox-avatar");
    ImGui::TextUnformatted("Roblox Avatar Editor");
    muted("Opens Roblox in your browser to change your avatar's skin tone and clothing. Roblox handles sign-in and saves changes to your account.");
    if (primary("Open Roblox Avatar Editor")) openOutside("https://www.roblox.com/my/avatar");
    endCard();
}

void pageAppearance() {
    beginCard("themes");
    ImGui::TextUnformatted("Theme");
    std::vector<std::pair<std::string, std::string>> list;
    for (auto &b : builtinThemes()) list.push_back({b.id, b.title});
    if (g_edit.theme.find('/') != std::string::npos) list.push_back({g_edit.theme, fs::path(g_edit.theme).filename().string()});
    for (auto &[id, title] : list) {
        ImGui::PushID(id.c_str());
        Theme t;
        std::string error;
        loadThemeByName(id, t, error);
        ImVec2 at = ImGui::GetCursorScreenPos();
        float h = ImGui::GetFrameHeight(), w = px(72);
        auto *d = ImGui::GetWindowDrawList();
        uint32_t three[3] = {t.background, t.card, t.accent};
        for (int i = 0; i < 3; i++) d->AddRectFilled({at.x + w * float(i) / 3, at.y}, {at.x + w * float(i + 1) / 3, at.y + h}, col(three[i]));
        d->AddRect(at, {at.x + w, at.y + h}, col(g_theme.border));
        ImGui::Dummy({w, h});
        ImGui::SameLine();
        if (g_edit.theme == id ? primary(title.c_str(), {px(200), 0}) : ImGui::Button(title.c_str(), {px(200), 0})) g_edit.theme = id;
        ImGui::PopID();
    }
    endCard();
    beginCard("css");
    ImGui::TextUnformatted("Your own CSS");
    muted("A theme is a small .css file with colours, corner radius, font size and a background picture.");
    if (ImGui::Button("Open a .css file...")) pickFile(false);
    ImGui::SameLine();
    if (ImGui::Button("Make a starter theme")) {
        fs::path f = g_paths.data / "themes/my-theme.css";
        std::error_code ec;
        if (fs::exists(f, ec) || writeFile(f, "/* Change the values, save, then choose this file again in Chablis. */\n:root {\n    --background: #202020;\n    --sidebar: #1a1a1a;\n"
                "    --card: #2b2b2b;\n    --border: #3a3a3a;\n    --text: #ffffff;\n    --muted: #b9b5aa;\n    --accent: #e6c35c;\n    --accent-text: #241c04;\n"
                "    --good: #a9cf6e;\n    --warning: #f2b84f;\n    --bad: #ff9085;\n    --radius: 7px;\n    --font-size: 16px;\n"
                "    --background-image: none; /* or url(picture.png), next to this file */\n}\n")) {
            g_edit.theme = f.string();
            openOutside(f.string());
        } else toast("Couldn't write " + f.string(), true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload")) { useTheme(g_edit.theme); }
    endCard();
}

std::string changeLabel(const Change &c) {
    std::string k = c.key == "fps" ? "Frame rate cap" : c.key == "sky" ? "Sky" : c.key == "theme" ? "Theme" : c.key == "closeOnLeave" ? "Close on leave" : c.key.substr(5);
    auto show = [](const std::string &v) { 
        if (v.rfind("builtin:", 0) == 0) for (auto &b : builtinSkies()) if (v == "builtin:" + b.id) return b.title;
        for (auto &b : builtinThemes()) if (v == b.id) return std::string(b.title);
        return v.empty() ? std::string("not set") : v;
    };
    return k + ":  " + show(c.before) + "  ->  " + show(c.after);
}

void pageShare() {
    beginCard("universal-preset");
    ImGui::TextUnformatted("Universal Preset");
    muted("Share your selected sky and supported texture replacements in one file. Only share pictures you have permission to share.");
    ImGui::BeginDisabled(busy(g_pickJob) || busy(g_presetJob) || busy(g_launchJob) || busy(g_skyJob));
    if (ImGui::Button("Export preset")) pickPreset(PresetPick::Export);
    ImGui::SameLine();
    if (ImGui::Button("Open preset")) pickPreset(PresetPick::Import);
    if (g_presetPreview) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", g_presetPreview->summary().c_str());
        muted("Applying saves the sky choice and replaces the textures listed here. Close Roblox first.");
        if (primary("Apply preset")) {
            g_presetApplying = true;
            g_presetJob = job([preset = g_presetPreview] {
                PresetDone done;
                done.ok = preset->apply(g_paths, done.sky, done.message);
                return done;
            });
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel preview")) g_presetPreview.reset();
    }
    ImGui::EndDisabled();
    if (busy(g_presetJob)) muted(g_presetApplying ? "Applying preset..." : "Working on preset...");
    endCard();

    beginCard("export");
    ImGui::TextUnformatted("Share your settings");
    muted("Copies one string with your flags, frame rate cap, built-in sky and built-in theme. No pictures, folders or account details.");
    if (primary("Copy my string")) { ImGui::SetClipboardText(exportString(g_edit).c_str()); toast("Copied."); }
    endCard();
    beginCard("import");
    ImGui::TextUnformatted("Use someone else's");
    ImGui::InputTextMultiline("##string", &g_import[0], g_import.size(), {-1, px(84)}, ImGuiInputTextFlags_WordWrap);
    if (ImGui::Button("Check it")) {
        g_changes.clear();
        if (readString(g_import.c_str(), g_edit, g_changes, g_importNotes, g_importError) && g_changes.empty()) g_importNotes.push_back("Nothing to change: you already have these settings.");
    }
    ImGui::SameLine();
    if (ImGui::Button("Paste")) if (const char *t = ImGui::GetClipboardText()) std::snprintf(&g_import[0], g_import.size(), "%s", t);
    if (!g_importError.empty()) coloured(g_theme.bad, g_importError);
    for (auto &n : g_importNotes) coloured(g_theme.warning, n);
    if (!g_changes.empty()) {
        ImGui::Separator();
        ImGui::TextUnformatted("Pick what to change");
        for (size_t i = 0; i < g_changes.size(); i++) {
            ImGui::PushID(int(i));
            tick(changeLabel(g_changes[i]).c_str(), &g_changes[i].ticked);
            ImGui::PopID();
        }
        auto n = std::count_if(g_changes.begin(), g_changes.end(), [](const Change &c) { return c.ticked; });
        ImGui::BeginDisabled(n == 0);
        if (primary(("Apply " + std::to_string(n) + (n == 1 ? " change" : " changes")).c_str())) {
            g_edit = applyTicked(g_edit, g_changes);
            g_changes.clear();
            g_importNotes.clear();
            std::fill(g_import.begin(), g_import.end(), '\0');
            toast("Applied. Save to keep them.");
        }
        ImGui::EndDisabled();
    }
    endCard();
}

// When signing in, settings and the private unlock move to the account's own
// folder; the developer account (CatDesu) unlocks Private without a key. Guest
// and signed-out use the shared folder.
void applyProfile(const std::string &user) {
    g_paths.profile = user.empty() ? fs::path{} : g_paths.data / "users" / user;
    if (!g_paths.profile.empty()) {
        std::error_code ec;
        fs::create_directories(g_paths.profile, ec);
        if (developerUser(user)) { std::string e; unlockDeveloper(g_paths, e); }
    }
}

// Point Chablis at this account's folder (or the shared one for guest/signed-out)
// and reload the settings that live there.
void switchProfile(const std::string &user) {
    autosave();  // keep the outgoing profile's unsaved edits before moving
    applyProfile(user);
    std::string heads;
    g_saved = g_edit = loadSettings(g_paths, &heads);
    if (!heads.empty()) toast(heads, true);
    useTheme(g_edit.theme);
    g_librarySky = g_edit.sky;
#ifdef CHABLIS_PRIVATE
    if (findPrivateSky(g_edit.sky)) g_librarySky.clear();
#endif
}

#ifdef CHABLIS_PRIVATE
// The Private page shows only to a signed-in account: the developer account, one
// that has already unlocked it, or any signed-in account when this build carries
// keys (so they can enter one). Guests and the signed-out never see it.
bool privateVisible() {
    if (g_user.empty()) return false;
    return developerUser(g_user) || privateUnlocked(g_paths) || !privateKeyHashes().empty();
}
#endif

void pageAbout() {
    beginCard("about");
    big("Chablis " CHABLIS_VERSION, 22);
    muted("Build " CHABLIS_BUILD ". Part of catberry, by CatDesuFR.");
    muted("Not affiliated with Roblox, Sober or Fleasion. Asset sources and licences are listed in CREDITS.md.");
    if (ImGui::Button("Source code")) openOutside("https://github.com/CatDesuFR/catberry/tree/chablis");
    endCard();
    beginCard("account");
    if (g_guest) {
        ImGui::TextUnformatted("Browsing as guest.");
        muted("Sign in to keep settings on an account and to unlock Chablis Private.");
        if (ImGui::Button("Sign in")) { g_guest = false; switchProfile(""); }
    } else {
        std::string who = "Signed in as " + g_user + ".";
        ImGui::TextUnformatted(who.c_str());
        muted("Accounts are local to this device.");
        if (ImGui::Button("Sign out")) {
            logout(g_paths);
            g_user.clear();
            g_guest = false;
            switchProfile("");
            g_loginName[0] = 0;
            for (char &c : g_loginPass) c = 0;
            for (char &c : g_loginPass2) c = 0;
        }
    }
    endCard();
    beginCard("undo");
    ImGui::TextUnformatted("Undo everything");
    muted("Puts Sober's flags, frame rate cap, sky and textures back to how they were before Chablis. Your Chablis settings stay.");
    ImGui::BeginDisabled(busy(g_launchJob));
    if (ImGui::Button("Undo Chablis's changes")) {
        std::string message;
        bool ok = undoAll(g_paths, message);
        g_replRead = false;
        toast(message, !ok);
    }
    ImGui::EndDisabled();
    endCard();
}

// ---- Games & Users ----
char g_gamesQuery[80] = "";
bool g_usersMode = false;      // false = games, true = users
bool g_robloxLoggedIn = false; // Sober holds a Roblox session
bool g_gamesChecked = false;   // login state refreshed since the page opened
bool g_haveGame = false;
roblox::GameInfo g_gameInfo;
bool g_haveUser = false;
roblox::UserInfo g_userInfo;
std::string g_gamesError;

struct GameLookup {
    bool ok = false;
    roblox::GameInfo game;
    std::string error;
};
struct UserLookup {
    bool ok = false;
    roblox::UserInfo user;
    std::string error;
};
struct VoteDone {
    bool ok = false;
    bool like = false;
    std::string error;
};
struct FriendsDone {
    bool ok = false;
    std::vector<roblox::FriendPresence> friends;
    std::string error;
};
std::future<GameLookup> g_gameJob;
std::future<UserLookup> g_userJob;
std::future<VoteDone> g_voteJob;
std::future<FriendsDone> g_friendsJob;
std::vector<roblox::FriendPresence> g_friends;
bool g_haveFriends = false;
std::string g_friendsError;

std::string homeDir() {
    const char *h = std::getenv("HOME");
    return h ? h : "";
}
fs::path soberCookieFile() { return roblox::defaultSoberCookieFile(homeDir()); }
void refreshRobloxLogin() { g_robloxLoggedIn = roblox::loggedIn(soberCookieFile()); }

void startGameLookup(const std::string &placeId) {
    if (busy(g_gameJob)) return;
    g_haveGame = false;
    g_gamesError.clear();
    g_gameJob = job([placeId] {
        GameLookup r;
        // Read the session cookie on the worker thread so it never lingers in UI
        // state; lookups work logged out too.
        const std::string cookie = roblox::readSessionCookie(roblox::defaultSoberCookieFile(homeDir()));
        r.ok = roblox::lookupGame(roblox::liveFetcher(), cookie, placeId, r.game, r.error);
        return r;
    });
}

void startUserLookup(const std::string &query) {
    if (busy(g_userJob)) return;
    g_haveUser = false;
    g_gamesError.clear();
    const roblox::Query kind = roblox::classifyQuery(query, true);
    g_userJob = job([query, kind] {
        UserLookup r;
        if (kind == roblox::Query::UserId)
            r.ok = roblox::lookupUserById(roblox::liveFetcher(), query, r.user, r.error);
        else if (kind == roblox::Query::Username)
            r.ok = roblox::lookupUserByName(roblox::liveFetcher(), query, r.user, r.error);
        else
            r.error = "Type a user id or username.";
        return r;
    });
}

void startVote(const std::string &universeId, bool like) {
    if (busy(g_voteJob)) return;
    g_voteJob = job([universeId, like] {
        VoteDone r;
        r.like = like;
        const std::string cookie = roblox::readSessionCookie(roblox::defaultSoberCookieFile(homeDir()));
        r.ok = roblox::castVote(roblox::liveFetcher(), cookie, universeId, like, r.error);
        return r;
    });
}

void startFriends() {
    if (busy(g_friendsJob)) return;
    g_friendsError.clear();
    g_friendsJob = job([] {
        FriendsDone r;
        const std::string cookie = roblox::readSessionCookie(roblox::defaultSoberCookieFile(homeDir()));
        r.ok = roblox::myFriendsPresence(roblox::liveFetcher(), cookie, r.friends, r.error);
        return r;
    });
}

void submitGamesQuery() {
    refreshRobloxLogin(); // pick up a Sober sign-in that happened while the app was open
    const std::string q = g_gamesQuery;
    if (g_usersMode) {
        if (roblox::classifyQuery(q, true) == roblox::Query::Invalid) {
            g_gamesError = "Type a user id or a username (3-20 letters, digits or _).";
            return;
        }
        startUserLookup(q);
    } else {
        if (roblox::classifyQuery(q, false) != roblox::Query::GameId) {
            g_gamesError = "Type a numeric game (place) id — copy it from a game with right-click.";
            return;
        }
        startGameLookup(q);
    }
}

void gameCard(const roblox::GameInfo &g) {
    beginCard("game-result");
    big(g.name.c_str(), 20);
    if (ImGui::BeginPopupContextItem("game-ctx")) {
        if (ImGui::MenuItem("Copy game id")) {
            ImGui::SetClipboardText(g.placeId.c_str());
            toast("Copied game id " + g.placeId + ".");
        }
        ImGui::EndPopup();
    }
    if (!g.creator.empty()) muted("By " + g.creator);
    muted("Place id " + g.placeId + "  \xc2\xb7  Universe " + g.universeId);
    muted(std::to_string(g.playing) + " playing  \xc2\xb7  " + std::to_string(g.up) + " likes  \xc2\xb7  " +
          std::to_string(g.down) + " dislikes");
    if (ImGui::Button("Copy game id")) {
        ImGui::SetClipboardText(g.placeId.c_str());
        toast("Copied game id " + g.placeId + ".");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(busy(g_launchJob));
    if (ImGui::Button("Launch this game")) {
        startLaunch({}, "roblox://experiences/start?placeId=" + g.placeId);
        toast("Starting Sober into this game...");
    }
    ImGui::EndDisabled();
    if (g_robloxLoggedIn) {
        ImGui::BeginDisabled(busy(g_voteJob));
        if (ImGui::Button("Like")) startVote(g.universeId, true);
        ImGui::SameLine();
        if (ImGui::Button("Dislike")) startVote(g.universeId, false);
        ImGui::EndDisabled();
    }
    endCard();
}

void userCard(const roblox::UserInfo &u) {
    beginCard("user-result");
    big((u.displayName.empty() ? u.name : u.displayName).c_str(), 20);
    if (ImGui::BeginPopupContextItem("user-ctx")) {
        if (ImGui::MenuItem("Copy user id")) {
            ImGui::SetClipboardText(u.userId.c_str());
            toast("Copied user id " + u.userId + ".");
        }
        ImGui::EndPopup();
    }
    if (!u.displayName.empty() && u.displayName != u.name) muted("@" + u.name);
    muted("User id " + u.userId);
    if (ImGui::Button("Copy user id")) {
        ImGui::SetClipboardText(u.userId.c_str());
        toast("Copied user id " + u.userId + ".");
    }
    endCard();
}

void pageGames() {
    if (!g_gamesChecked) {
        refreshRobloxLogin();
        g_gamesChecked = true;
        if (g_robloxLoggedIn) startFriends();
    }
    GameLookup gl;
    if (take(g_gameJob, gl)) {
        if (gl.ok) {
            g_gameInfo = gl.game;
            g_haveGame = true;
            g_gamesError.clear();
        } else {
            g_haveGame = false;
            g_gamesError = gl.error;
        }
    }
    UserLookup ul;
    if (take(g_userJob, ul)) {
        if (ul.ok) {
            g_userInfo = ul.user;
            g_haveUser = true;
            g_gamesError.clear();
        } else {
            g_haveUser = false;
            g_gamesError = ul.error;
        }
    }
    VoteDone vd;
    if (take(g_voteJob, vd)) toast(vd.ok ? (vd.like ? "Liked." : "Disliked.") : vd.error, !vd.ok);

    beginCard("games-search");
    if (ImGui::RadioButton("Games", !g_usersMode)) {
        g_usersMode = false;
        g_gamesError.clear();
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Users", g_usersMode)) {
        g_usersMode = true;
        g_gamesError.clear();
    }
    const char *hint = g_usersMode ? "User id or username" : "Game (place) id";
    const bool enter = ImGui::InputTextWithHint("##gamesq", hint, g_gamesQuery, sizeof g_gamesQuery,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool looking = busy(g_gameJob) || busy(g_userJob);
    ImGui::BeginDisabled(looking);
    const bool go = ImGui::Button("Look up");
    ImGui::EndDisabled();
    if ((enter || go) && !looking) submitGamesQuery();
    if (looking) muted("Looking up...");
    if (!g_gamesError.empty()) ImGui::TextColored(rgba(0xE05555FF), "%s", g_gamesError.c_str());
    muted(g_robloxLoggedIn ? "Signed in to Roblox through Sober \xe2\x80\x94 voting is on."
                           : "Not signed in to Roblox (sign in through Sober to vote).");
    endCard();

    if (!g_usersMode && g_haveGame) gameCard(g_gameInfo);
    if (g_usersMode && g_haveUser) userCard(g_userInfo);

    if (g_robloxLoggedIn) {
        beginCard("friends");
        ImGui::TextUnformatted("Friends in game");
        ImGui::SameLine();
        ImGui::BeginDisabled(busy(g_friendsJob));
        if (ImGui::Button("Refresh")) startFriends();
        ImGui::EndDisabled();
        FriendsDone fd;
        if (take(g_friendsJob, fd)) {
            if (fd.ok) {
                g_friends = fd.friends;
                g_haveFriends = true;
                g_friendsError.clear();
            } else {
                g_friendsError = fd.error;
            }
        }
        if (busy(g_friendsJob)) muted("Loading friends...");
        if (!g_friendsError.empty()) ImGui::TextColored(rgba(0xE05555FF), "%s", g_friendsError.c_str());
        if (g_haveFriends) {
            int inGame = 0;
            for (const auto &f : g_friends) {
                if (f.presenceType != 2 || f.placeId.empty()) continue; // only friends joinable in a game
                ++inGame;
                ImGui::PushID(f.userId.c_str());
                const std::string label = f.name.empty() ? ("User " + f.userId) : f.name;
                ImGui::BeginDisabled(busy(g_launchJob));
                if (ImGui::Button("Join")) {
                    startLaunch({}, "roblox://experiences/start?placeId=" + f.placeId);
                    toast("Joining " + label + "...");
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::TextUnformatted(label.c_str());
                if (ImGui::BeginPopupContextItem("friend-ctx")) {
                    if (ImGui::MenuItem("Copy user id")) {
                        ImGui::SetClipboardText(f.userId.c_str());
                        toast("Copied user id " + f.userId + ".");
                    }
                    ImGui::EndPopup();
                }
                if (!f.lastLocation.empty()) muted("in " + f.lastLocation);
                ImGui::PopID();
            }
            if (inGame == 0) muted("No friends are in a game right now.");
        }
        endCard();
    }
}

#ifdef CHABLIS_PRIVATE

void privateSkyTiles() {
    beginCard("private-skies");
    ImGui::TextUnformatted("66 Mods skies");
    muted("These skies appear in games that use Roblox's default sky.");
    const float available = ImGui::GetContentRegionAvail().x;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const int columns = std::clamp(int((available + gap) / (px(240) + gap)), 1, 3);
    const float width = std::min(px(240), (available - gap * (columns - 1)) / columns);
    int shown = 0;
    for (const auto &sky : kPrivateSkies) {
        const auto folder = privateSkyFolder(sky);
        std::error_code ec;
        if (folder.empty() || !fs::is_directory(folder, ec)) continue;
        if (shown % columns) ImGui::SameLine();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        skyTile(sky.id, sky.title, width);
        ImGui::PopTextWrapPos();
        ++shown;
    }
    if (!shown) muted("The private sky folders are missing beside this build.");
    if (findPrivateSky(g_edit.sky) && ImGui::CollapsingHeader("Look around the selected sky"))
        skyLibraryPreview(g_edit.sky);
    endCard();
}

void worldCupSounds(const fs::path &root) {
    beginCard("world-cup");
    ImGui::TextUnformatted("66 Mods World Cup sounds");
    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec)) {
        muted("The private pack folder is missing beside this build.");
    } else {
        muted("Preview the hit effects here. For in-game use, follow the Studio workflow under Sounds for experiences you can edit and where you have permission to upload the audio.");
        const auto folder = root / "sounds";
        for (const auto &[name, title] : kWorldCupSounds) {
            const auto file = folder / name;
            ImGui::BeginDisabled(!fs::is_regular_file(file, ec));
            ImGui::PushID(name);
            if (ImGui::Button(title) && !songPlay(file.string())) toast("Couldn't preview that sound.", true);
            ImGui::SameLine();
            if (ImGui::Button("Add to My Build")) {
                g_buildSound = std::string("private:") + name;
                toast("Added the sound reference to My Build.");
            }
            ImGui::PopID();
            ImGui::EndDisabled();
        }
        if (ImGui::Button("Stop preview")) songStop();
        if (ImGui::Button("Copy sound folder path")) ImGui::SetClipboardText(folder.c_str());
    }
    endCard();
}

void pagePrivate() {
    beginCard("private");
    ImGui::TextUnformatted("Access");
    bool unlocked = privateUnlocked(g_paths);
    if (unlocked) {
        muted("Unlocked. The licensed skies and extras in this build are available.");
        if (ImGui::Button("Lock again")) {
            lockPrivate(g_paths);
            unlocked = false;
            for (const auto &sound : kWorldCupSounds)
                songStop((privateAssetFolder() / "66mods-world-cup" / "sounds" / sound.first).string());
            toast("Locked. Enter a key to unlock again.", false);
        }
    } else {
        muted("Enter your Chablis Private key to unlock the licensed skies and extras.");
        static char key[64] = {};
        bool enter = ImGui::InputTextWithHint("##privatekey", "CHABLIS-XXXXX-XXXXX-XXXXX", key, sizeof key, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::Button("Unlock") || enter) {
            std::string err;
            if (unlockPrivate(g_paths, key, err)) {
                key[0] = '\0';
                toast("Unlocked.", false);
            } else {
                toast(err, true);
            }
        }
    }
    endCard();
    if (unlocked) {
        privateSkyTiles();
        const auto root = privateAssetFolder();
        worldCupSounds(root.empty() ? fs::path{} : root / "66mods-world-cup");
    }
}
#endif

// ---- settings workspace ----
constexpr Icon kPageIcons[kPageCount] = {IPlay, IPlay, IGlobe, IPicture, ISliders, IGlobe, ISpeaker, IPicture, IDrop, ILink, IInfo
#ifdef CHABLIS_PRIVATE
                                         , IDrop
#endif
};

void sidebarGroup(const char *label, std::initializer_list<Page> pages) {
    ImGui::Spacing();
    ImGui::PushFont(nullptr, g_theme.fontSize - 2);
    ImGui::Indent(px(10));
    muted(label);
    ImGui::Unindent(px(10));
    ImGui::PopFont();

    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {0, .5f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {px(34), px(4)});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
    for (Page page : pages) {
        bool selected = g_page == page;
        ImGui::PushStyleColor(ImGuiCol_Button, rgba(g_theme.accent, selected ? .18f : 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgba(g_theme.accent, selected ? .24f : .10f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgba(g_theme.accent, .30f));
        if (ImGui::Button(kPages[page], {-FLT_MIN, std::max(px(30), ImGui::GetFrameHeight())})) g_page = page;
        ImGui::PopStyleColor(3);

        ImVec2 p = ImGui::GetItemRectMin();
        float h = ImGui::GetItemRectSize().y;
        selected = g_page == page;
        if (selected)
            ImGui::GetWindowDrawList()->AddRectFilled({p.x + px(1), p.y + h * .25f},
                                                     {p.x + px(4), p.y + h * .75f}, col(g_theme.accent), px(2));
        icon(kPageIcons[page], {p.x + px(11), p.y + (h - px(16)) / 2}, px(16),
             col(selected ? g_theme.text : g_theme.muted));
    }
    ImGui::PopStyleVar(3);
}

void sidebar(float width, float height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(g_theme.sidebar));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(12), px(14)});
    ImGui::BeginChild("navigation", {width, height}, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    ImVec2 brand = ImGui::GetCursorScreenPos();
    drawLogo(brand, px(42));
    ImGui::Dummy({px(42), px(42)});
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(8));
    big("Chablis", 22);
    ImGui::Spacing();
    ImGui::Separator();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(8), px(3)});
    sidebarGroup("Roblox", {Launcher, Saves, Games, Global, Engine});
    sidebarGroup("Customization", {Mods, Sounds, Textures, Appearance});
    sidebarGroup("Manage", {Share, About});
#ifdef CHABLIS_PRIVATE
    if (privateVisible()) sidebarGroup("Private", {Private});
#endif
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

void pageHeader() {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float badge = px(42);
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + badge, p.y + badge},
                                              col(g_theme.accent, .14f), ImGui::GetStyle().FrameRounding);
    icon(kPageIcons[g_page], {p.x + px(11), p.y + px(11)}, px(20), col(g_theme.text));
    ImGui::Dummy({badge, badge});
    ImGui::SameLine(0, px(13));
    ImGui::BeginGroup();
    big(kPages[g_page], 28);
    muted(kPageAbout[g_page]);
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
}

void settingsPage(float width, float height) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(24), px(18)});
    ImGui::BeginChild("workspace", {width, height}, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    pageHeader();

    // Each page keeps its own scroll position when switching sections.
    if (ImGui::BeginChild(kPages[g_page], {}, ImGuiChildFlags_NavFlattened)) {
        ImGui::BeginDisabled(g_presetApplying);
        switch (g_page) {
        case Launcher: pageLauncher(); break;
        case Saves: pageSaves(); break;
        case Games: pageGames(); break;
        case Mods: pageMods(); break;
        case Engine: pageEngine(); break;
        case Global: pageGlobal(); break;
        case Sounds: pageSounds(); break;
        case Textures: pageTextures(); break;
        case Appearance: pageAppearance(); break;
        case Share: pageShare(); break;
        case About: pageAbout(); break;
#ifdef CHABLIS_PRIVATE
        case Private: pagePrivate(); break;
#endif
        }
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
    ImGui::EndChild();
}

void settingsFooter(float height) {
    auto *d = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetWindowWidth();
    d->AddRectFilled(p, {p.x + width, p.y + height}, col(g_theme.sidebar));
    d->AddLine(p, {p.x + width, p.y}, col(g_theme.border));

    const auto &style = ImGui::GetStyle();
    float gap = style.ItemSpacing.x;
    float padding = px(18);
    float y = ImGui::GetCursorPosY() + std::floor((height - ImGui::GetFrameHeight()) / 2);
    bool dirty = !sameSettings(g_edit, g_saved);
    ImGui::SetCursorPos({padding + px(16), y});
    ImGui::AlignTextToFramePadding();
    d->AddCircleFilled({p.x + padding + px(4), p.y + height / 2}, px(4),
                       col(dirty ? g_theme.warning : g_theme.good));
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(dirty ? g_theme.warning : g_theme.muted));
    ImGui::TextUnformatted(dirty ? "Unsaved changes" : "Settings saved");
    ImGui::PopStyleColor();

    float discardWidth = ImGui::CalcTextSize("Discard").x + style.FramePadding.x * 2;
    float saveWidth = ImGui::CalcTextSize("Save").x + style.FramePadding.x * 2;
    float launchWidth = std::max(ImGui::CalcTextSize("Review and Launch").x, ImGui::CalcTextSize("Starting...").x)
                        + style.FramePadding.x * 2 + px(12);
    ImGui::SetCursorPos({width - padding - discardWidth - saveWidth - launchWidth - gap * 2, y});
    ImGui::BeginDisabled(!dirty || g_presetApplying);
    if (ImGui::Button("Discard", {discardWidth, 0})) g_edit = g_saved;
    ImGui::SameLine();
    if (ImGui::Button("Save", {saveWidth, 0}) && save())
        toast(g_status.running ? "Saved. It takes effect the next time Roblox starts." : "Saved.");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(changingAssets());
    if (primary(busy(g_launchJob) ? "Starting...###launch" : "Review and Launch###launch", {launchWidth, 0})) {
        g_launchBuild.reset();
        ImGui::OpenPopup("Review launch");
    }
    ImGui::EndDisabled();
}

void doLogin() {
    std::string err;
    if (g_loginRegister && std::string(g_loginPass) != std::string(g_loginPass2)) {
        g_loginError = "The passwords don't match.";
        return;
    }
    if (g_loginRegister && !registerAccount(g_paths, g_loginName, g_loginPass, err)) {
        g_loginError = err;
        return;
    }
    if (!loginAccount(g_paths, g_loginName, g_loginPass, err)) {
        g_loginError = err;
        return;
    }
    g_user = currentUser(g_paths);
    g_guest = false;
    switchProfile(g_user);  // load this account's settings; dev account unlocks Private
    g_loginError.clear();
    for (char &c : g_loginPass) c = 0;  // don't leave the password in memory
    for (char &c : g_loginPass2) c = 0;
}

// Shown in place of the main screen until someone signs in on this device.
void screenLogin() {
    ImVec2 view = ImGui::GetWindowSize();
    float w = px(340);
    ImGui::SetCursorPos({std::max(px(16), (view.x - w) / 2), std::max(px(48), view.y * 0.20f)});
    ImGui::BeginGroup();

    ImVec2 logoAt = ImGui::GetCursorScreenPos();
    drawLogo({logoAt.x + (w - px(46)) / 2, logoAt.y}, px(46));
    ImGui::Dummy({w, px(46)});
    ImGui::Spacing();

    auto centre = [&](const char *t, float size, uint32_t colour) {
        ImGui::PushFont(nullptr, size);
        float tw = ImGui::CalcTextSize(t).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (w - tw) / 2));
        ImGui::PushStyleColor(ImGuiCol_Text, rgba(colour));
        ImGui::TextUnformatted(t);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    };
    centre("Chablis", 26, g_theme.text);
    centre(g_loginRegister ? "Create your account" : "Sign in to continue", g_theme.fontSize, g_theme.muted);
    ImGui::Spacing();
    ImGui::Spacing();

    bool submit = false;
    ImGui::PushItemWidth(w);
    ImGui::InputTextWithHint("##user", "Username", g_loginName, sizeof g_loginName);
    ImGui::Spacing();
    if (ImGui::InputTextWithHint("##pass", "Password", g_loginPass, sizeof g_loginPass,
                                 ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue))
        submit = true;
    if (g_loginRegister) {
        ImGui::Spacing();
        if (ImGui::InputTextWithHint("##pass2", "Confirm password", g_loginPass2, sizeof g_loginPass2,
                                     ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue))
            submit = true;
    }
    ImGui::PopItemWidth();
    ImGui::Spacing();

    if (primary(g_loginRegister ? "Create account" : "Sign in", {w, 0})) submit = true;
    if (submit) doLogin();

    if (!g_loginError.empty()) {
        ImGui::Spacing();
        coloured(g_theme.bad, g_loginError);
    }

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, 0);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgba(g_theme.accent, .12f));
    if (ImGui::Button(g_loginRegister ? "Have an account? Sign in" : "New here? Create an account", {w, 0})) {
        g_loginRegister = !g_loginRegister;
        g_loginError.clear();
    }
    ImGui::PopStyleColor(2);
    ImGui::Spacing();
    if (ImGui::Button("Continue as guest", {w, 0})) { g_guest = true; g_loginError.clear(); }
    ImGui::EndGroup();
}

void screenSettings(float footerHeight) {
    ImVec2 view = ImGui::GetWindowSize(), origin = ImGui::GetWindowPos();
    float side = px(184 + std::max(0.f, g_theme.fontSize - 16) * 4);
    float body = view.y - footerHeight;
    sidebar(side, body);
    ImGui::SameLine(0, 0);
    settingsPage(view.x - side, body);
    ImGui::GetWindowDrawList()->AddLine({origin.x + side, origin.y}, {origin.x + side, origin.y + body}, col(g_theme.border));

    ImGui::SetCursorPos({0, body});
    settingsFooter(footerHeight);
    if (g_launchBuild && !ImGui::IsPopupOpen("Review launch")) ImGui::OpenPopup("Review launch");
    ImGui::SetNextWindowSizeConstraints({px(390), 0}, {px(600), FLT_MAX});
    if (ImGui::BeginPopupModal("Review launch", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (g_launchBuild) {
            ImGui::TextWrapped("%s", g_launchBuild->name.c_str());
            ImGui::TextWrapped("%s", g_launchBuild->look.summary().c_str());
            muted("Allowlisted texture slots omitted here return to their original overlay state. Confirm and play uses this sky for the launch. Load for editing makes it your current sky.");
            showSoundAndPlace(g_launchBuild->sound, g_launchBuild->placeId);
        } else {
            ImGui::TextWrapped("Sky: %s", skyTitle(g_edit.sky).c_str());
            for (const auto &r : loadReplacements(g_paths))
                for (const auto &target : replaceableAssets())
                    if (target.apkPath == r.apkPath) ImGui::TextWrapped("Texture: %s", target.title.c_str());
        }
        ImGui::Text("%d FPS | %zu FastFlags | Close on leave: %s", g_edit.fps, g_edit.flags.size(), g_edit.closeOnLeave ? "On" : "Off");
        muted("The sky applies in experiences using Roblox’s default sky. Audio references play here and can be set up separately in Roblox Studio.");
        muted("Chablis checks Sober again before applying changes. To restore after playing, close Roblox and use Stop and restore on the Launcher page.");
        const bool ready = g_statusKnown && g_status.installed && g_status.runningKnown && !g_status.running;
        if (!g_statusKnown) muted("Checking whether Sober is ready…");
        else if (!g_status.installed) muted("Install Sober before launching.");
        else if (!g_status.runningKnown) muted("Chablis couldn't check whether Roblox is open.");
        else if (g_status.running) muted("Close Roblox to apply these changes.");
        ImGui::BeginDisabled(!ready || changingAssets());
        if (ImGui::Button("Confirm and play") && save()) {
            startLaunch(std::move(g_launchBuild));
            g_launchBuildId.clear();
            ImGui::CloseCurrentPopup();
        }
        if (g_launchBuild) {
            ImGui::SameLine();
            if (ImGui::Button("Load for editing")) {
                g_slotJob = job([build = std::move(g_launchBuild), id = g_launchBuildId] {
                    SlotDone result;
                    result.id = id;
                    result.build = build;
                    result.applied = true;
                    OverlayLock lock(g_paths, result.message);
                    if (lock && !blockedWhileRunning(result.message))
                        result.ok = build->look.applyBuild(g_paths, result.sky, result.message, true);
                    if (result.ok) result.message = "Loaded " + build->name + " into Builds.";
                    return result;
                });
                g_launchBuildId.clear();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            g_launchBuild.reset();
            g_launchBuildId.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    packWindow();
}

void collect() {
    if (take(g_previewJob, g_preview)) {
        if (g_previewTexture) platformFreeTexture(g_previewTexture);
        g_previewTexture = 0;
        g_skyYaw = g_skyPitch = 0;
    }
    SlotDone slot;
    if (take(g_slotJob, slot)) {
        if (slot.ok && slot.saved) {
            g_buildId = slot.id;
            refreshBuilds();
        }
        if (slot.applied) {
            g_replRead = false;
            if (slot.ok) {
                g_saved.sky = g_edit.sky = slot.sky;
                g_buildSound = slot.build->sound;
                g_buildPlace = slot.build->placeId;
                g_buildId = slot.id;
                std::snprintf(g_buildName, sizeof g_buildName, "%s", slot.build->name.c_str());
                std::snprintf(g_buildGame, sizeof g_buildGame, "%s", slot.build->game.c_str());
            }
        } else if (slot.ok && !slot.saved) {
            if (slot.useConfig && slot.build) {
                autosave();                              // keep the outgoing config first
                g_saved = g_edit = slot.build->config;   // make the save's settings active
                save();
                g_buildSound = slot.build->sound;
            }
            g_launchBuild = std::move(slot.build);
            g_launchBuildId = slot.id;
        }
        if (!slot.message.empty()) toast(slot.message, !slot.ok);
    }
    LaunchDone l;
    if (take(g_launchJob, l)) {
        bool ok = l.result == LaunchResult::Started;
        toast(ok ? (l.message.empty() ? "Roblox is starting." : l.message) : l.message, !ok);
        g_replRead = false;
        g_statusNext = Clock::now();
    }
    if (take(g_statusJob, g_status)) { g_statusKnown = true; g_statusNext = Clock::now() + std::chrono::seconds(4); }
    if (!busy(g_statusJob) && !g_minimized && Clock::now() >= g_statusNext)
        g_statusJob = job([] { Status s; s.installed = soberInstalled(); s.running = s.installed && soberRunning(&s.runningKnown); return s; });
    take(g_listJob, g_list);
    take(g_rulesJob, g_open);
    take(g_fleasionJob, g_fleasion);
    SoundDone sound;
    if (take(g_soundJob, sound)) {
        if (sound.ok) {
            g_soundsRead = false;
            toast("Sound added to your library.");
        } else toast(sound.error, true);
    }
    SkyDone sky;
    if (take(g_skyJob, sky)) {
        if (sky.sky.empty()) toast(sky.error, true);
        else {
            g_pictures.erase(skyFace(sky.sky).string());
            g_edit.sky = sky.sky;
            toast("Sky chosen. Save to keep it.");
        }
    }
    PresetDone preset;
    if (take(g_presetJob, preset)) {
        if (g_presetApplying) {
            g_presetApplying = false;
            g_replRead = false;
            if (preset.ok) {
                g_saved.sky = g_edit.sky = preset.sky;
                g_presetPreview.reset();
            }
        }
        if (preset.preview) g_presetPreview = std::move(preset.preview);
        if (!preset.message.empty()) toast(preset.message, !preset.ok);
    }
    Picked p;
    if (take(g_pickJob, p)) {
        if (!p.error.empty()) toast(p.error, true);
        else if (!p.localSky.empty()) {
            g_localSkies = std::move(p.localSkies);
            g_librarySky = std::move(p.localSky);
            g_localSkyError.clear();
            toast(p.localSkyMessage);
        }
    }
    if (!p.path.empty()) {
        std::string error;
        if (!p.texturePreview.rgb.empty()) {
            clearLocalTexture();
            g_selectedTexture = p.path;
            if (p.chosenTexture &&
                std::find(g_bundledTextures.begin(), g_bundledTextures.end(), g_selectedTexture) == g_bundledTextures.end() &&
                std::find(g_chosenTextures.begin(), g_chosenTextures.end(), g_selectedTexture) == g_chosenTextures.end())
                g_chosenTextures.push_back(g_selectedTexture);
            g_localTexture = uploadPicture(p.texturePreview);
            g_softerTexture = uploadPicture(p.softerTexture);
            g_localTextureSize = {float(p.texturePreview.w), float(p.texturePreview.h)};
        } else if (p.preset == PresetPick::Import) {
            g_presetPreview.reset();
            g_presetJob = job([file = fs::path(p.path)] {
                PresetDone done;
                auto preview = std::make_shared<UniversalPreset>();
                if (preview->read(file, done.message)) done.preview = std::move(preview);
                return done;
            });
        } else if (p.preset == PresetPick::Export) {
            g_presetJob = job([file = fs::path(p.path), sky = g_edit.sky] {
                PresetDone done;
                done.ok = exportPreset(g_paths, sky, file, done.message);
                if (done.ok) done.message = "Universal Preset exported.";
                return done;
            });
        } else if (p.sound) {
            g_soundJob = job([source = fs::path(p.path)] {
                SoundDone d;
                d.ok = importSound(g_paths, source, d.error);
                return d;
            });
        } else if (!p.asset.empty()) {
            if (replaceAssetSafely(g_paths, p.asset, p.path, error)) toast("Texture replaced. It takes effect the next time Roblox starts.");
            else toast(error, true);
            g_replRead = false;
        } else if (p.sky) {
            std::array<Image, 6> faces;
            std::error_code ec;
            if (loadFaces(p.path, faces, error))
                g_librarySky = g_edit.sky = (fs::is_directory(p.path, ec) ? "folder:" : "image:") + p.path;
            else toast(error, true);
        } else {
            Theme t;
            if (loadThemeByName(p.path, t, error)) g_edit.theme = p.path;
            else toast(error, true);
        }
    }
    if (g_edit.theme != g_themeName) useTheme(g_edit.theme);
}
} // namespace

ImVec4 appBackground() { return rgba(g_theme.background); }

void appInit(float scale) {
    g_scale = std::clamp(scale, .75f, 3.f);
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    io.FontDefault = io.Fonts->AddFontFromMemoryCompressedTTF(roboto_compressed_data, roboto_compressed_size, 17.f, &cfg);
    g_paths = findPaths(std::getenv("HOME"));
    readLocalSkies(g_paths, g_localSkies, g_localSkyError);
    const auto exeDir = platformExeDir();
    if (!exeDir.empty()) g_textureFolder = fs::path(exeDir) / "local-textures";
    g_user = currentUser(g_paths);
    applyProfile(g_user);  // per-account settings + private unlock when signed in
    g_builds = listBuilds(g_paths);
    std::string heads;
    g_saved = g_edit = loadSettings(g_paths, &heads);
#ifdef CHABLIS_PRIVATE
    if (!findPrivateSky(g_edit.sky))
#endif
        g_librarySky = g_edit.sky;
    if (!heads.empty()) toast(heads, true);
    useTheme(g_edit.theme);
    if (const char *page = std::getenv("CHABLIS_PAGE"))  // open on a page (for checking the look)
        for (int i = 0; i < kPageCount; i++)
            if (std::strcmp(page, kPages[i]) == 0) g_page = static_cast<Page>(i);
    if (const char *text = std::getenv("CHABLIS_IMPORT")) {
        std::snprintf(&g_import[0], g_import.size(), "%s", text);
        readString(text, g_edit, g_changes, g_importNotes, g_importError);
    }
}

void appFrame() {
    collect();
    auto *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    if (!g_theme.backgroundImage.empty())
        if (ImTextureID t = picture(g_theme.backgroundImage, 1600, 1000)) {
            ImGui::GetWindowDrawList()->AddImage(t, vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y});
            ImGui::GetWindowDrawList()->AddRectFilled(vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y}, col(g_theme.background, .82f));
        }
    float footerHeight = ImGui::GetFrameHeight() + px(22);
    if (g_user.empty() && !g_guest) screenLogin();
    else screenSettings(footerHeight);
    ImGui::End();

    if (!g_toast.empty() && Clock::now() < g_toastUntil) {
        float w = std::min(px(560), vp->Size.x * .8f);
        ImVec2 ts = ImGui::CalcTextSize(g_toast.c_str(), nullptr, false, w);
        ImVec2 pad{px(18), px(12)};
        ImVec2 a{vp->Pos.x + vp->Size.x - ts.x - pad.x * 2 - px(18),
                 vp->Pos.y + vp->Size.y - footerHeight - ts.y - pad.y * 2 - px(12)};
        ImVec2 b{a.x + ts.x + pad.x * 2, a.y + ts.y + pad.y * 2};
        auto *d = ImGui::GetForegroundDrawList();
        d->AddRectFilled(a, b, col(g_theme.card), px(10));
        d->AddRect(a, b, col(g_toastBad ? g_theme.bad : g_theme.good), px(10), 0, px(2));
        d->AddText(nullptr, 0, {a.x + pad.x, a.y + pad.y}, col(g_theme.text), g_toast.c_str(), nullptr, w);
    }
}

bool appBusy() {
    return busy(g_pickJob) || busy(g_previewJob) || busy(g_slotJob) || busy(g_launchJob) || busy(g_listJob) || busy(g_rulesJob) || busy(g_skyJob) ||
           busy(g_fleasionJob) || busy(g_soundJob) || busy(g_presetJob) || (!g_statusKnown && busy(g_statusJob));
}
void appSetMinimized(bool minimized) { g_minimized = minimized; }
void appShutdown() {
    autosave();  // persist unsaved settings to the current profile on exit
    // Never stop halfway through changing files; anything else can be left.
    if (busy(g_slotJob)) g_slotJob.wait();
    if (busy(g_launchJob)) g_launchJob.wait();
    if (busy(g_skyJob)) g_skyJob.wait();
    if (busy(g_soundJob)) g_soundJob.wait();
    if (busy(g_presetJob)) g_presetJob.wait();
    songShutdown();
    clearLocalTexture();
    if (g_previewTexture) platformFreeTexture(g_previewTexture);
    for (auto &[file, tex] : g_pictures) if (tex) platformFreeTexture(tex);
    g_pictures.clear();
}
