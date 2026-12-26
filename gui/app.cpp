#include "app.h"

#include "audio.h"
#include "font.h"
#include "../src/fetch.h"
#include "../src/launch.h"
#include "../src/packs.h"
#include "../src/process.h"
#include "../src/share.h"
#include "../src/sky.h"
#include "../src/theme.h"
#include "../src/assets.h"
#include "../src/flagsets.h"
#include "stb_image.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <future>
#include <map>

namespace {
using Clock = std::chrono::steady_clock;
enum Page { Launcher, Mods, Engine, Global, Sounds, Appearance, Share, About, PageCount };
const char *kPages[PageCount] = {"Launcher", "Mods", "Engine", "Global", "Sounds", "Appearance", "Share", "About"};
const char *kPageAbout[PageCount] = {
    "How Roblox starts and closes.", "Skies and community packs.", "Graphics settings and FastFlags.", "Settings Roblox keeps for every game.",
    "Sound packs, through Fleasion.", "How Chablis looks.", "Pass your settings to a friend.", "Versions, credits and undo."};

Paths g_paths;
Settings g_saved, g_edit;
Theme g_theme;
std::string g_themeName;
float g_scale = 1;
bool g_home = true, g_minimized = false;
int g_page = Launcher;

std::string g_toast;
bool g_toastBad = false;
Clock::time_point g_toastUntil;
void muted(const std::string &text);

// Work that would stall the window runs on its own thread; results come back here.
const char *kOops = "Something went wrong. Try again.";
struct Status { bool installed = false, running = false; };
struct LaunchDone { LaunchResult result = LaunchResult::Failed; std::string message = kOops; };
struct PackList { bool ok = false; std::vector<Pack> packs; std::string note; };
struct PackRules { bool ok = false; Pack pack; std::vector<Rule> rules; std::vector<std::string> notes; std::string error = kOops; };
struct SkyDone { std::string sky, error = kOops; };
struct Picked { std::string path; bool sky = false; std::string asset; };
std::future<Status> g_statusJob;
std::future<LaunchDone> g_launchJob;
std::future<PackList> g_listJob;
std::future<PackRules> g_rulesJob;
std::future<SkyDone> g_skyJob;
std::future<Picked> g_pickJob;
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
bool g_replRead = false;
std::string g_setToDelete;
std::string g_import(kMaxString + 1, '\0');
std::vector<Change> g_changes;
std::vector<std::string> g_importNotes;
std::string g_importError;
std::map<std::string, ImTextureID> g_pictures;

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
    ImGui::BeginChild(id, {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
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

// Small line icons for the sidebar and the home screen, in a box of side `s`.
enum Icon { IPlay, IPicture, ISliders, IGlobe, ISpeaker, IDrop, ILink, IInfo, IGear, IArrow };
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
    case IGear:
        d->AddCircle(P(.5f, .5f), s * .27f, c, 24, t * 1.3f);
        for (int i = 0; i < 8; i++) {
            float a = float(i) * .7854f, x = std::cos(a), y = std::sin(a);
            d->AddLine(P(.5f + x * .30f, .5f + y * .30f), P(.5f + x * .44f, .5f + y * .44f), c, t * 1.7f);
        }
        break;
    case IArrow: d->PathLineTo(P(.35f, .18f)); d->PathLineTo(P(.67f, .5f)); d->PathLineTo(P(.35f, .82f)); d->PathStroke(c, 0, t); break;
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
        std::vector<unsigned char> four;
        for (size_t i = 0; i < cut.rgb.size(); i += 3) { four.insert(four.end(), {cut.rgb[i], cut.rgb[i + 1], cut.rgb[i + 2], 255}); }
        tex = platformTexture(four.data(), w, h);
    }
    return g_pictures[key] = tex;
}

fs::path skyFace(const std::string &sky) {
    fs::path folder;
    if (sky.rfind("image:", 0) == 0) return sky.substr(6);
    if (sky.rfind("folder:", 0) == 0) folder = sky.substr(7);
    for (auto &b : builtinSkies()) if (sky == "builtin:" + b.id) folder = b.folder;
    std::error_code ec;
    for (auto &e : fs::directory_iterator(folder, ec)) {
        std::string stem = e.path().stem().string();
        std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (stem.size() >= 2 && stem.compare(stem.size() - 2, 2, "ft") == 0) return e.path();
    }
    return {};
}

void openOutside(const std::string &what) {
    std::thread([what] { captureOutputQuiet({"xdg-open", what}); }).detach();
}

void pickFile(bool sky, bool folder) {
    if (busy(g_pickJob)) return;
    g_pickJob = job([sky, folder] {
        Picked p;
        p.sky = sky;
        std::string cmd = folder ? "if command -v kdialog >/dev/null; then kdialog --getexistingdirectory \"$HOME\"; else zenity --file-selection --directory; fi"
                          : sky  ? "if command -v kdialog >/dev/null; then kdialog --getopenfilename \"$HOME\" 'Pictures (*.png *.jpg *.jpeg)'; else zenity --file-selection; fi"
                                 : "if command -v kdialog >/dev/null; then kdialog --getopenfilename \"$HOME\" 'Themes (*.css)'; else zenity --file-selection; fi";
        captureOutput({"sh", "-c", cmd + " 2>/dev/null"}, p.path);
        while (!p.path.empty() && (p.path.back() == '\n' || p.path.back() == '\r')) p.path.pop_back();
        return p;
    });
}

void pickAsset(const std::string &apkPath) {
    if (busy(g_pickJob)) return;
    g_pickJob = job([apkPath] {
        Picked p;
        p.asset = apkPath;
        std::string cmd = "if command -v kdialog >/dev/null; then kdialog --getopenfilename \"$HOME\" 'PNG images (*.png)'; else zenity --file-selection; fi";
        captureOutput({"sh", "-c", cmd + " 2>/dev/null"}, p.path);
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
void startLaunch() {
    if (busy(g_launchJob)) return;
    g_launchJob = job([s = g_saved] {
        LaunchDone d;
        d.message.clear();
        d.result = launch(g_paths, s, d.message);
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

void pageLauncher() {
    beginCard("sober");
    ImGui::TextUnformatted("Sober");
    if (!g_statusKnown) muted("Checking...");
    else if (!g_status.installed) {
        coloured(g_theme.warning, "Not installed. Chablis uses Sober to run Roblox on Linux.");
        if (ImGui::Button("Get Sober")) openOutside("https://sober.vinegarhq.org/");
    } else coloured(g_theme.good, g_status.running ? "Installed. Roblox is open: changes take effect the next time it starts." : "Installed and ready.");
    endCard();
    switchCard("Close on leave", "Close Roblox when you leave a game, instead of showing Roblox's home page.", &g_edit.closeOnLeave);
    beginCard("again");
    ImGui::TextUnformatted("After Roblox updates");
    muted("Chablis checks your sky every time you launch, and rebuilds it if Roblox changed. If Roblox stores its sky in a new way, you get the normal sky back.");
    endCard();
}

void skyTile(const std::string &sky, const std::string &title, float w) {
    bool chosen = g_edit.sky == sky;
    float h = std::round(w * .56f);
    ImGui::PushID(sky.c_str());
    ImGui::BeginGroup();
    ImVec2 at = ImGui::GetCursorScreenPos(), to{at.x + w, at.y + h};
    if (ImGui::InvisibleButton("pick", {w, h}, ImGuiButtonFlags_EnableNav)) g_edit.sky = sky;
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
    ImGui::TextUnformatted((title + (chosen ? "  (chosen)" : "")).c_str());
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    ImGui::PopID();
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
    beginCard("sky");
    ImGui::TextUnformatted("Sky");
    muted("Shows in games that use Roblox's default sky. Games with their own sky, like RIVALS, keep it.");
    std::vector<std::pair<std::string, std::string>> tiles = {{"", "Roblox's own"}};
    for (auto &b : builtinSkies()) tiles.push_back({"builtin:" + b.id, b.title});
    if (!g_edit.sky.empty() && g_edit.sky.rfind("builtin:", 0) != 0) tiles.push_back({g_edit.sky, "Yours"});
    float gap = ImGui::GetStyle().ItemSpacing.x, w = std::floor((ImGui::GetContentRegionAvail().x - gap * 3) / 4);
    for (size_t i = 0; i < tiles.size(); i++) {
        if (i % 4) ImGui::SameLine();
        skyTile(tiles[i].first, tiles[i].second, w);
    }
    if (ImGui::Button("Use a panorama...")) pickFile(true, false);
    ImGui::SameLine();
    if (ImGui::Button("Use six pictures...")) pickFile(true, true);
    for (auto &c : conflicts(g_edit)) if (c.find("sky") != std::string::npos) coloured(g_theme.warning, c);
    endCard();

    beginCard("textures");
    ImGui::TextUnformatted("Custom textures");
    muted("Swap one of Roblox's own textures for your own PNG. It stays through Roblox updates, like your sky, and takes effect the next time Roblox starts.");
    if (!g_replRead) {
        g_repl = loadReplacements(g_paths);
        g_replRead = true;
    }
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

    beginCard("packs");
    ImGui::TextUnformatted("Community packs");
    muted("From Fleasion's public gallery. Chablis downloads a pack from its creator's page when you open it.");
    if (!g_listAsked) askList();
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
    // Lower only when an imported string or "chablis fps" says so.
    ImGui::Text("Frame rate cap: %d FPS", g_edit.fps);
    muted("Chablis sets the highest cap for you every time you launch. " + std::to_string(kMaxFps) + " is the most Roblox allows.");
    if (g_edit.fps != kMaxFps && primary(("Back to " + std::to_string(kMaxFps)).c_str())) g_edit.fps = kMaxFps;
    endCard();
}

void pageSounds() {
    if (g_fleasion < 0 && !busy(g_fleasionJob))
        g_fleasionJob = job([] {
            TempDir tmp;
            fs::path f = fs::path(tmp.path()) / "readme";
            std::string text;
            if (!packFetch("https://raw.githubusercontent.com/fleasion/Fleasion/HEAD/README.md", f, 4 << 20) || !readFile(f, text)) return 2;
            return text.find("currently does not work") == std::string::npos ? 1 : 0;
        });
    beginCard("fleasion");
    ImGui::TextUnformatted("Fleasion");
    muted("Games download their sounds while you play, so changing them needs Fleasion, a separate app.");
    if (g_fleasion < 0) muted("Checking whether it works...");
    else if (g_fleasion == 0) coloured(g_theme.warning, "Not working right now: its makers say Roblox has blocked it. You can still save packs for later.");
    else if (g_fleasion == 1) coloured(g_theme.good, "Its makers no longer say it is blocked.");
    else muted("Couldn't check whether it works. Look on its page.");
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
    muted("Original sounds that come with Chablis, for your own Fleasion setup.");
    auto skies = builtinSkies();
    fs::path folder = skies.empty() ? fs::path() : skies[0].folder.parent_path().parent_path() / "sounds";
    static const std::pair<const char *, const char *> kSounds[] = {{"hit", "Hit"}, {"headshot", "Headshot"}, {"kill", "Kill"}, {"click", "Click"}, {"win", "Win"}, {"lose", "Lose"}};
    for (auto &[id, title] : kSounds) {
        if (&title != &kSounds[0].second) ImGui::SameLine();
        if (ImGui::Button(title) && !songPlay((folder / (std::string(id) + ".wav")).string())) toast("Couldn't play that sound.", true);
    }
    if (!folder.empty() && ImGui::Button("Open the folder")) openOutside(folder.string());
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
    if (ImGui::Button("Open a .css file...")) pickFile(false, false);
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

void pageAbout() {
    beginCard("about");
    big("Chablis " CHABLIS_VERSION, 22);
    muted("Build " CHABLIS_BUILD ". Part of catberry, by CatDesuFR.");
    muted("Not affiliated with Roblox, Sober or Fleasion. The built-in skies and sounds are original.");
    if (ImGui::Button("Source code")) openOutside("https://github.com/CatDesuFR/catberry/tree/chablis");
    endCard();
    beginCard("undo");
    ImGui::TextUnformatted("Undo everything");
    muted("Puts Sober's flags, frame rate cap, sky and textures back to how they were before Chablis. Your Chablis settings stay.");
    if (ImGui::Button("Undo Chablis's changes")) {
        std::string message;
        bool ok = undoAll(g_paths, message);
        toast(message, !ok);
    }
    endCard();
}

// ---- the two screens ----
// A wide button with an icon, a title, a line about it and an arrow.
bool menuButton(const char *id, Icon which, const char *title, const std::string &about, float w, bool main) {
    float h = px(78);
    ImVec2 at = ImGui::GetCursorScreenPos();
    bool hit = ImGui::InvisibleButton(id, {w, h}, ImGuiButtonFlags_EnableNav);
    bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible), down = ImGui::IsItemActive();
    float dim = ImGui::GetStyle().Alpha;  // lower while disabled
    ImVec4 back = main ? blend(g_theme.accent, down ? 0x000000FF : 0xFFFFFFFF, down ? .12f : hot ? .14f : 0) : blend(g_theme.card, g_theme.muted, down ? .22f : hot ? .12f : 0);
    back.w = dim;
    uint32_t fg = main ? g_theme.accentText : g_theme.text;
    auto *d = ImGui::GetWindowDrawList();
    float r = g_theme.radius * g_scale;
    d->AddRectFilled(at, {at.x + w, at.y + h}, ImGui::ColorConvertFloat4ToU32(back), r);
    if (!main) d->AddRect(at, {at.x + w, at.y + h}, col(g_theme.border), r);
    icon(which, {at.x + px(20), at.y + (h - px(26)) / 2}, px(26), col(fg, dim));
    icon(IArrow, {at.x + w - px(32), at.y + (h - px(16)) / 2}, px(16), col(fg, dim * .8f));
    ImFont *f = ImGui::GetFont();
    float x = at.x + px(64), big = px(19), small = px(14);
    d->AddText(f, big, {x, at.y + px(16)}, col(fg, dim), title);
    d->PushClipRect(at, {at.x + w - px(40), at.y + h}, true);
    d->AddText(f, small, {x, at.y + px(43)}, col(main ? g_theme.accentText : g_theme.muted, dim * (main ? .85f : 1)), about.c_str());
    d->PopClipRect();
    return hit;
}

void screenHome() {
    ImVec2 view = ImGui::GetWindowSize(), at = ImGui::GetWindowPos();
    float half = std::round(view.x * .42f), size = std::min(px(190), half * .6f), top = (view.y - size) / 2 - px(56);
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + half, at.y + view.y}, col(g_theme.sidebar));
    drawLogo({at.x + (half - size) / 2, at.y + top}, size);
    auto centred = [&](const char *text, float font, float y, uint32_t c) {
        ImGui::PushFont(nullptr, font);
        ImGui::SetCursorPos({(half - ImGui::CalcTextSize(text).x) / 2, y});
        ImGui::PushStyleColor(ImGuiCol_Text, rgba(c));
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    };
    centred("Chablis", 36, top + size + px(16), g_theme.text);
    centred("Roblox, your way", 15, top + size + px(62), g_theme.muted);
    centred("Build " CHABLIS_BUILD "    Ver " CHABLIS_VERSION, 14, view.y - px(40), g_theme.muted);

    bool open = g_statusKnown && g_status.running, missing = g_statusKnown && !g_status.installed;
    float x = half + px(44), w = view.x - x - px(44), y = (view.y - px(78) * 2 - px(12)) / 2;
    std::string sky = g_saved.sky.empty() ? "Roblox's own sky" : "Your own sky";
    for (auto &b : builtinSkies()) if (g_saved.sky == "builtin:" + b.id) sky = b.title;
    std::string mine = sky + "  |  " + std::to_string(g_saved.fps) + " FPS cap  |  " + std::to_string(g_saved.flags.size()) + (g_saved.flags.size() == 1 ? " flag" : " flags");
    ImGui::SetCursorPos({x, y});
    ImGui::BeginDisabled(busy(g_launchJob) || open);
    if (menuButton("launch", IPlay, busy(g_launchJob) ? "Starting..." : open ? "Roblox is open" : "Launch Roblox",
                   open ? "Close it to launch with new settings" : missing ? "Sober isn't installed yet. See Settings." : mine, w, true)) startLaunch();
    ImGui::EndDisabled();
    ImGui::SetCursorPos({x, y + px(90)});
    if (menuButton("settings", IGear, "Settings", "Skies, FastFlags, frame rate, themes and sharing", w, false)) g_home = false;
}

void screenSettings() {
    static const Icon kIcons[PageCount] = {IPlay, IPicture, ISliders, IGlobe, ISpeaker, IDrop, ILink, IInfo};
    float side = px(210), foot = px(62), row = px(38);
    ImVec2 view = ImGui::GetWindowSize(), at = ImGui::GetWindowPos();
    auto *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + side, at.y + view.y}, col(g_theme.sidebar));
    drawLogo({at.x + px(16), at.y + px(16)}, px(38));
    ImGui::SetCursorPos({px(64), px(22)});
    big("Chablis", 21);
    for (int i = 0; i < PageCount; i++) {
        // About sits at the bottom, apart from the settings.
        ImGui::SetCursorPos({px(8), i == About ? view.y - row - px(12) : px(74) + float(i) * (row + px(4))});
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = side - px(16);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("page", {w, row}, ImGuiButtonFlags_EnableNav)) g_page = i;
        bool on = g_page == i, hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
        ImGui::PopID();
        float r = std::min(g_theme.radius, 9.f) * g_scale;
        if (on || hot) d->AddRectFilled(p, {p.x + w, p.y + row}, col(g_theme.muted, on ? .20f : .11f), r);
        if (on) d->AddRectFilled({p.x, p.y + row * .27f}, {p.x + px(3), p.y + row * .73f}, col(g_theme.accent), px(2));
        icon(kIcons[i], {p.x + px(14), p.y + (row - px(17)) / 2}, px(17), col(on ? g_theme.accent : g_theme.text, on ? 1 : .85f));
        d->AddText({p.x + px(44), p.y + (row - ImGui::GetTextLineHeight()) / 2}, col(g_theme.text), kPages[i]);
    }

    ImGui::SetCursorPos({side + px(8), px(6)});
    ImGui::BeginChild("page", {view.x - side - px(8), view.y - foot - px(6)}, ImGuiChildFlags_AlwaysUseWindowPadding);
    big(kPages[g_page], 28);
    muted(kPageAbout[g_page]);
    ImGui::PushID(g_page);
    switch (g_page) {
    case Launcher: pageLauncher(); break;
    case Mods: pageMods(); break;
    case Engine: pageEngine(); break;
    case Global: pageGlobal(); break;
    case Sounds: pageSounds(); break;
    case Appearance: pageAppearance(); break;
    case Share: pageShare(); break;
    default: pageAbout();
    }
    ImGui::PopID();
    ImGui::EndChild();
    packWindow();

    d->AddRectFilled({at.x + side, at.y + view.y - foot}, {at.x + view.x, at.y + view.y}, col(g_theme.sidebar));
    d->AddLine({at.x + side, at.y + view.y - foot}, {at.x + view.x, at.y + view.y - foot}, col(g_theme.border));
    bool dirty = !sameSettings(g_edit, g_saved);
    ImGui::SetCursorPos({side + px(26), view.y - foot + px(13)});
    ImGui::AlignTextToFramePadding();
    if (dirty) { ImGui::PushStyleColor(ImGuiCol_Text, rgba(g_theme.warning)); ImGui::TextUnformatted("Not saved yet"); ImGui::PopStyleColor(); }
    else ImGui::TextDisabled("Saved");
    float bw[3] = {px(90), px(90), px(160)}, gap = ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine(view.x - bw[0] - bw[1] - bw[2] - gap * 2 - px(26));
    if (ImGui::Button(dirty ? "Discard" : "Close", {bw[0], 0})) {
        g_edit = g_saved;
        g_home = !dirty;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Save", {bw[1], 0}) && save()) toast(g_status.running ? "Saved. It takes effect the next time Roblox starts." : "Saved.");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(busy(g_launchJob));
    if (primary("Save and Launch", {bw[2], 0}) && save()) startLaunch();
    ImGui::EndDisabled();
}

void collect() {
    LaunchDone l;
    if (take(g_launchJob, l)) {
        bool ok = l.result == LaunchResult::Started;
        toast(ok ? (l.message.empty() ? "Roblox is starting." : l.message) : l.message, !ok);
        g_statusNext = Clock::now();
    }
    if (take(g_statusJob, g_status)) { g_statusKnown = true; g_statusNext = Clock::now() + std::chrono::seconds(4); }
    if (!busy(g_statusJob) && !g_minimized && Clock::now() >= g_statusNext)
        g_statusJob = job([] { Status s; s.installed = soberInstalled(); s.running = s.installed && soberRunning(); return s; });
    take(g_listJob, g_list);
    take(g_rulesJob, g_open);
    take(g_fleasionJob, g_fleasion);
    SkyDone sky;
    if (take(g_skyJob, sky)) {
        if (sky.sky.empty()) toast(sky.error, true);
        else {
            g_pictures.erase(skyFace(sky.sky).string());
            g_edit.sky = sky.sky;
            toast("Sky chosen. Save to keep it.");
        }
    }
    Picked p;
    if (take(g_pickJob, p) && !p.path.empty()) {
        std::string error;
        if (!p.asset.empty()) {
            if (replaceAssetSafely(g_paths, p.asset, p.path, error)) toast("Texture replaced. It takes effect the next time Roblox starts.");
            else toast(error, true);
            g_replRead = false;
        } else if (p.sky) {
            std::array<Image, 6> faces;
            std::error_code ec;
            if (loadFaces(p.path, faces, error)) g_edit.sky = (fs::is_directory(p.path, ec) ? "folder:" : "image:") + p.path;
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
    std::string heads;
    g_saved = g_edit = loadSettings(g_paths, &heads);
    if (!heads.empty()) toast(heads, true);
    useTheme(g_edit.theme);
    if (const char *page = std::getenv("CHABLIS_PAGE"))  // open on a page (for checking the look)
        for (int i = 0; i < PageCount; i++)
            if (std::string(page) == kPages[i]) { g_home = false; g_page = i; }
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
    ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    if (!g_theme.backgroundImage.empty())
        if (ImTextureID t = picture(g_theme.backgroundImage, 1600, 1000)) {
            ImGui::GetWindowDrawList()->AddImage(t, vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y});
            ImGui::GetWindowDrawList()->AddRectFilled(vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y}, col(g_theme.background, .82f));
        }
    if (g_home) screenHome();
    else screenSettings();
    ImGui::End();

    if (!g_toast.empty() && Clock::now() < g_toastUntil) {
        float w = std::min(px(560), vp->Size.x * .8f);
        ImVec2 ts = ImGui::CalcTextSize(g_toast.c_str(), nullptr, false, w);
        ImVec2 pad{px(18), px(12)}, a{(vp->Size.x - ts.x) / 2 - pad.x, px(20)}, b{a.x + ts.x + pad.x * 2, a.y + ts.y + pad.y * 2};
        auto *d = ImGui::GetForegroundDrawList();
        d->AddRectFilled(a, b, col(g_theme.card), px(10));
        d->AddRect(a, b, col(g_toastBad ? g_theme.bad : g_theme.good), px(10), 0, px(2));
        d->AddText(nullptr, 0, {a.x + pad.x, a.y + pad.y}, col(g_theme.text), g_toast.c_str(), nullptr, w);
    }
}

bool appBusy() {
    return busy(g_launchJob) || busy(g_listJob) || busy(g_rulesJob) || busy(g_skyJob) || busy(g_fleasionJob) || (!g_statusKnown && busy(g_statusJob));
}
void appSetMinimized(bool minimized) { g_minimized = minimized; }
void appShutdown() {
    // Never stop halfway through changing files; anything else can be left.
    if (busy(g_launchJob)) g_launchJob.wait();
    if (busy(g_skyJob)) g_skyJob.wait();
    songShutdown();
    for (auto &[file, tex] : g_pictures) if (tex) platformFreeTexture(tex);
    g_pictures.clear();
}
