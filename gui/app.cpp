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
    "How Roblox starts and closes.", "Skies and community packs.", "FastFlags: Roblox's own hidden switches.", "Settings Roblox keeps for every game.",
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

// Work that would stall the window runs on its own thread; results come back here.
const char *kOops = "Something went wrong. Try again.";
struct Status { bool installed = false, running = false; };
struct LaunchDone { LaunchResult result = LaunchResult::Failed; std::string message = kOops; };
struct PackList { bool ok = false; std::vector<Pack> packs; std::string note; };
struct PackRules { bool ok = false; Pack pack; std::vector<Rule> rules; std::vector<std::string> notes; std::string error = kOops; };
struct SkyDone { std::string sky, error = kOops; };
struct Picked { std::string path; bool sky = false; };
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

char g_search[80] = "", g_flagName[140] = "", g_flagValue[210] = "", g_flagSearch[80] = "";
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
    st.WindowPadding = {18, 14};
    st.FramePadding = {13, 8};
    st.ItemSpacing = {10, 10};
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
// A card with a title, a line about it, and a switch on the right.
bool switchCard(const char *title, const char *about, bool *on) {
    beginCard(title);
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - px(90));
    ImGui::TextUnformatted(title);
    muted(about);
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    float h = ImGui::GetItemRectSize().y;
    rightSide(px(46));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(0.f, (h - px(26)) / 2));
    bool hit = toggle("##on", on);
    endCard();
    return hit;
}

// The logo: a glass of white wine.
void drawLogo(ImVec2 at, float s) {
    auto *d = ImGui::GetWindowDrawList();
    ImU32 line = col(g_theme.text), wine = col(g_theme.accent);
    auto P = [&](float x, float y) { return ImVec2{at.x + x * s, at.y + y * s}; };
    auto bowl = [&](float top) {  // the bowl's outline below height `top`
        for (int i = 0; i <= 40; i++) {
            float t = float(i) / 40, y = top + (.60f - top) * t, k = std::clamp((y - .06f) / .54f, 0.f, 1.f);
            d->PathLineTo(P(.5f - (.20f + .07f * std::sin(k * 2.2f)) * std::sqrt(std::max(0.f, 1 - std::pow(k, 5.f))), y));
        }
        for (int i = 40; i >= 0; i--) {
            float t = float(i) / 40, y = top + (.60f - top) * t, k = std::clamp((y - .06f) / .54f, 0.f, 1.f);
            d->PathLineTo(P(.5f + (.20f + .07f * std::sin(k * 2.2f)) * std::sqrt(std::max(0.f, 1 - std::pow(k, 5.f))), y));
        }
    };
    bowl(.29f);
    d->PathFillConcave(wine);
    bowl(.06f);
    d->PathStroke(line, ImDrawFlags_Closed, s * .024f);
    d->AddLine(P(.5f, .60f), P(.5f, .88f), line, s * .03f);
    d->AddLine(P(.33f, .895f), P(.67f, .895f), line, s * .035f);
    d->AddCircleFilled(P(.42f, .42f), s * .022f, col(0xFFFFFFFF, .75f));
    d->AddCircleFilled(P(.55f, .49f), s * .015f, col(0xFFFFFFFF, .75f));
    d->AddCircleFilled(P(.58f, .37f), s * .012f, col(0xFFFFFFFF, .75f));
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
        ImGui::Checkbox("Show packs with no stated licence", &g_edit.unlicensed);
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
                ImGui::Checkbox(g_open.rules[size_t(i)].name.c_str(), &g_open.rules[size_t(i)].ticked);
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

void pageEngine() {
    beginCard("notice");
    coloured(g_theme.warning, "Use FastFlags with care");
    muted("Roblox only accepts the flags listed here and ignores the rest. Chablis refuses flags people use to cheat. Changing flags is at your own risk: "
          "Roblox decides what is allowed, and can act on accounts.");
    endCard();
    for (auto &c : conflicts(g_edit)) coloured(g_theme.warning, c);

    beginCard("presets");
    ImGui::TextUnformatted("Presets");
    for (auto &p : presets()) {
        bool on = g_edit.flags == p.flags;
        if (on ? primary(p.name) : ImGui::Button(p.name)) g_edit.flags = p.flags;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        muted(p.about);
    }
    endCard();

    beginCard("known");
    ImGui::TextUnformatted("Flags Roblox accepts");
    ImGui::SetNextItemWidth(px(260));
    ImGui::InputTextWithHint("##flagsearch", "Search flags", g_flagSearch, sizeof g_flagSearch);
    std::string want = g_flagSearch;
    auto low = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); }); return s; };
    for (auto &f : knownFlags()) {
        if (low(std::string(f.name) + f.about).find(low(want)) == std::string::npos) continue;
        ImGui::Separator();
        ImGui::PushID(f.name);
        auto it = g_edit.flags.find(f.name);
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - px(200));
        ImGui::TextWrapped("%s", f.name);
        muted(std::string(f.about) + (f.suggest ? std::string(" Suggested: ") + f.suggest + "." : ""));
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        rightSide(px(150));
        ImGui::SetNextItemWidth(px(150));
        if (f.isSwitch) {
            int now = it == g_edit.flags.end() ? 0 : it->second == "true" ? 1 : 2;
            if (ImGui::Combo("##value", &now, "Not set\0On\0Off\0")) {
                if (now) g_edit.flags[f.name] = now == 1 ? "true" : "false";
                else g_edit.flags.erase(f.name);
            }
        } else {
            char value[12] = "";
            if (it != g_edit.flags.end()) std::snprintf(value, sizeof value, "%s", it->second.c_str());
            std::string hint = "Not set (" + std::to_string(f.lo) + "-" + std::to_string(f.hi) + ")", error;
            if (ImGui::InputTextWithHint("##value", hint.c_str(), value, sizeof value, ImGuiInputTextFlags_CharsDecimal)) {
                if (!*value) g_edit.flags.erase(f.name);
                else if (checkFlag(f.name, value, error)) g_edit.flags[f.name] = value;
                else toast(error, true);
            }
        }
        ImGui::PopID();
    }
    endCard();

    beginCard("own");
    ImGui::TextUnformatted("Other flags");
    muted("You can keep other flags here, but Roblox ignores them today.");
    std::string gone;
    for (auto &[name, value] : g_edit.flags) {
        if (findFlag(name)) continue;
        ImGui::PushID(name.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextWrapped("%s = %s", name.c_str(), value.c_str());
        rightSide(px(90));
        if (ImGui::Button("Remove", {px(90), 0})) gone = name;
        coloured(g_theme.warning, "Ignored by Roblox");
        ImGui::PopID();
    }
    if (!gone.empty()) g_edit.flags.erase(gone);
    ImGui::SetNextItemWidth(px(330));
    ImGui::InputTextWithHint("##name", "Flag name", g_flagName, sizeof g_flagName);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(130));
    ImGui::InputTextWithHint("##val", "Value", g_flagValue, sizeof g_flagValue);
    ImGui::SameLine();
    if (ImGui::Button("Add")) {
        std::string error;
        if (checkFlag(g_flagName, g_flagValue, error)) {
            g_edit.flags[g_flagName] = g_flagValue;
            g_flagName[0] = g_flagValue[0] = 0;
        } else toast(error, true);
    }
    endCard();
}

void pageGlobal() {
    beginCard("fps");
    ImGui::TextUnformatted("Frame rate cap");
    muted("Chablis sets Roblox's own cap. " + std::to_string(kMaxFps) + " is the highest it is known to accept.");
    ImGui::SetNextItemWidth(std::max(px(160), ImGui::GetContentRegionAvail().x - px(110)));
    ImGui::SliderInt("##fps", &g_edit.fps, 30, kMaxFps, "%d FPS", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();
    if (g_edit.fps == kMaxFps ? primary("Max", {px(90), 0}) : ImGui::Button("Max", {px(90), 0})) g_edit.fps = kMaxFps;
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
        if (fs::exists(f, ec) || writeFile(f, "/* Change the values, save, then choose this file again in Chablis. */\n:root {\n    --background: #faf5e4;\n    --sidebar: #f3ebcf;\n"
                "    --card: #ffffff;\n    --border: #e6dbb8;\n    --text: #3d3b22;\n    --muted: #666140;\n    --accent: #c79a2b;\n    --accent-text: #2b2405;\n"
                "    --good: #5f7f35;\n    --warning: #a65e00;\n    --bad: #b23a2e;\n    --radius: 12px;\n    --font-size: 17px;\n"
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
            ImGui::Checkbox(changeLabel(g_changes[i]).c_str(), &g_changes[i].ticked);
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
    muted("Puts Sober's flags, frame rate cap and sky back to how they were before Chablis. Your Chablis settings stay.");
    if (ImGui::Button("Undo Chablis's changes")) {
        std::string message;
        bool ok = undoAll(g_paths, message);
        toast(message, !ok);
    }
    endCard();
}

// ---- the two screens ----
void screenHome() {
    ImVec2 view = ImGui::GetWindowSize();
    float s = std::min(px(300), view.y * .5f), left = view.x * .5f - s - px(40), top = (view.y - s) / 2 - px(24);
    left = std::max(left, px(24));
    ImVec2 at = ImGui::GetWindowPos();
    drawLogo({at.x + left, at.y + top}, s * .86f);
    ImGui::PushFont(nullptr, 44);
    ImVec2 ts = ImGui::CalcTextSize("Chablis");
    ImGui::SetCursorPos({left + (s * .86f - ts.x) / 2, top + s * .86f});
    ImGui::TextUnformatted("Chablis");
    ImGui::PopFont();

    float bw = std::min(px(300), view.x * .4f), x = view.x * .5f + px(40), y = view.y / 2 - px(92);
    ImGui::SetCursorPos({x, y});
    ImGui::BeginDisabled(busy(g_launchJob) || (g_statusKnown && g_status.running));
    ImGui::PushFont(nullptr, 24);
    if (primary(busy(g_launchJob) ? "Starting..." : g_statusKnown && g_status.running ? "Roblox is open" : "Launch", {bw, px(66)})) startLaunch();
    ImGui::PopFont();
    ImGui::EndDisabled();
    ImGui::SetCursorPosX(x);
    ImGui::PushFont(nullptr, 20);
    if (ImGui::Button("Settings", {bw, px(54)})) g_home = false;
    ImGui::PopFont();
    ImGui::SetCursorPosX(x);
    ImGui::PushTextWrapPos(x + bw);
    if (g_statusKnown && !g_status.installed) coloured(g_theme.warning, "Sober isn't installed. Open Settings to get it.");
    else {
        std::string sky = "Roblox's own sky";
        for (auto &b : builtinSkies()) if (g_saved.sky == "builtin:" + b.id) sky = b.title;
        if (!g_saved.sky.empty() && g_saved.sky.rfind("builtin:", 0) != 0) sky = "Your sky";
        muted(sky + ", " + std::to_string(g_saved.fps) + " FPS cap, " + std::to_string(g_saved.flags.size()) + (g_saved.flags.size() == 1 ? " flag" : " flags"));
    }
    ImGui::PopTextWrapPos();

    std::string foot = "Build " CHABLIS_BUILD "     Ver " CHABLIS_VERSION;
    ts = ImGui::CalcTextSize(foot.c_str());
    ImGui::SetCursorPos({(view.x - ts.x) / 2, view.y - ts.y - px(18)});
    muted(foot);
}

void screenSettings() {
    float side = px(190), foot = px(64);
    ImVec2 view = ImGui::GetWindowSize(), at = ImGui::GetWindowPos();
    auto *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + side, at.y + view.y}, col(g_theme.sidebar));
    drawLogo({at.x + px(14), at.y + px(14)}, px(42));
    ImGui::SetCursorPos({px(60), px(20)});
    big("Chablis", 23);
    ImGui::SetCursorPosY(px(74));
    for (int i = 0; i < PageCount; i++) {
        ImGui::SetCursorPosX(px(12));
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0.f, .5f});
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (g_page == i) d->AddRectFilled(p, {p.x + side - px(24), p.y + px(36)}, col(g_theme.accent, .30f), std::min(g_theme.radius, 9.f) * g_scale);
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4{0, 0, 0, 0});
        if (ImGui::Selectable((std::string("   ") + kPages[i]).c_str(), g_page == i, 0, {side - px(24), px(36)})) g_page = i;
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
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
        if (p.sky) {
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
