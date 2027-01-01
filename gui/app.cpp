#include "app.h"

#include "audio.h"

#include "font.h"
#include "logic.h"
#include "runner.h"

#include "../src/accounts.h"
#include "../src/keys.h"

#include <imgui_internal.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "../third_party/stb_image.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
constexpr bool kWindows = true;
#else
constexpr bool kWindows = false;
#endif

const char *kRepo = "https://github.com/CatDesuFR/catberry";
const char *kReleasesApi = "https://api.github.com/repos/CatDesuFR/catberry/releases?per_page=100";
const char *kCreatorsUrl = "https://raw.githubusercontent.com/CatDesuFR/catberry/main/creators/creators.json";

// The Android app's colours.
const ImVec4 kBerry{0xB9 / 255.f, 0x8C / 255.f, 1.f, 1.f};
const ImVec4 kLeaf{0x7B / 255.f, 0xD8 / 255.f, 0x8F / 255.f, 1.f};
const ImVec4 kNight{0x14 / 255.f, 0x11 / 255.f, 0x20 / 255.f, 1.f};
const ImVec4 kCard{0x1F / 255.f, 0x1A / 255.f, 0x2E / 255.f, 1.f};
const ImVec4 kMuted{0.62f, 0.58f, 0.72f, 1.f};
const ImVec4 kWarn{1.f, 0.72f, 0.30f, 1.f};

struct ToolInfo {
    const char *name, *title, *what;
};
const ToolInfo kToolInfo[] = {
    {"ac", "ac", "Autoclicker: clicks, scrolls or presses a key at the rate you choose."},
    {"mtools", "mtools", "Macro recorder, background hotkey macros and quick click."},
    {"roofce", "roofce", "Wallpaper manager for Linux on Wayland: live videos and more."},
    {"cbmm", "cbmm", "Catberry's Mod Menu for Geometry Dash (Geode)."},
    {"vskm", "vskm", "Vencord plugins for Vesktop."},
    {"scan", "scan", "PC check for cheats: Roblox, CS2 and Easy Anti-Cheat games."},
    {"spotifyao", "spotifyao", "Spotify add-ons: import songs, SoundCloud links, local edits, themes."},
    {"chablis", "Chablis", "Launch Roblox through Sober and customize its settings."},
    {"olive", "Olive", "Launcher for LarpCity: skies, sounds, mods, save copies and themes."},
};

enum class Tab { Dashboard, Tools, Creators };

// ------------------------------------------------------------------ files and downloads

fs::path cacheDir() {
#ifdef _WIN32
    const char *base = std::getenv("LOCALAPPDATA");
    fs::path dir = base ? fs::path(base) / "catberry" / "cache" : fs::temp_directory_path() / "catberry";
#else
    const char *xdg = std::getenv("XDG_CACHE_HOME");
    const char *home = std::getenv("HOME");
    fs::path dir = xdg && *xdg ? fs::path(xdg) / "catberry" : fs::path(home ? home : "/tmp") / ".cache" / "catberry";
#endif
    std::error_code ec;
    fs::create_directories(dir / "gui", ec);
    return dir / "gui";
}

std::string readFile(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Downloads with curl (on Windows 10/11 it's built in), hidden.
bool fetch(const std::string &url, const fs::path &file) {
    std::string out;
    fs::path part = file;
    part += ".part";
    bool ok = capture({kWindows ? "curl.exe" : "curl", "-sL", "--retry", "2", "--max-time", "60", "-H",
                       "User-Agent: catberry-gui", "-o", part.string(), "-w", "%{http_code}", url},
                      out);
    std::error_code ec;
    if (!ok || out.size() < 3 || out.compare(out.size() - 3, 1, "2") != 0) {
        fs::remove(part, ec);
        return false;
    }
    fs::rename(part, file, ec);
    return !ec;
}

std::string catberryExe() {
    std::string dir = platformExeDir();
    if (!dir.empty()) {
        fs::path p = fs::path(dir) / (kWindows ? "catberry.exe" : "catberry");
        if (fs::exists(p)) return p.string();
    }
    return "catberry";
}

std::string hashName(const std::string &url) {
    // A file name for a cached download (FNV-1a of the URL + its extension).
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : url) h = (h ^ c) * 1099511628211ull;
    std::string ext = url.size() > 4 ? url.substr(url.find_last_of('.')) : "";
    if (ext.size() > 5 || ext.find('/') != std::string::npos) ext = ".img";
    char buf[32];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
    return buf + ext;
}

// ------------------------------------------------------------------ state

struct Image {
    std::vector<unsigned char> rgba;
    int w = 0, h = 0;
    ImTextureID tex = 0;
    bool failed = false;
};

struct Data {
    std::mutex m;
    std::vector<GuiRelease> releases;
    std::map<std::string, std::string> installed;
    std::string launcherVersion;
    std::string vskmList;
    std::vector<GuiCreator> creators;
    std::map<std::string, Image> images;  // by URL
    std::map<std::string, std::string> songs;  // URL -> downloaded file
    bool offline = false, creatorsFailed = false, loadedOnce = false;
    std::string releasesChecked;  // "14:05"
};

Data g_data;
Runner g_run;
Tab g_tab = Tab::Dashboard;
std::string g_running;       // the command shown in the log ("catberry install ac")
bool g_showLog = false;
size_t g_answeredAt = std::string::npos;  // output length when the last question was answered
std::string g_message;       // a line under the header after a command
float g_scale = 1.f;
bool g_minimized = false;
ImFont *g_font = nullptr;

// The account. Read again after each change here and each command.
std::string g_user, g_id;
bool g_guest = false;                   // "Continue without an account"
std::map<std::string, bool> g_mayUse;   // the tools that need a key
bool g_registering = false;
char g_nameField[40] = "", g_passField[128] = "", g_againField[128] = "", g_keyField[160] = "", g_folderField[1024] = "";
std::string g_loginError, g_keyMessage;
bool g_keyOk = false;
std::future<std::string> g_login;       // the error, or "" when it worked

void loadAccount() {
    g_user = currentUser(accountsDir());
    g_id = g_user.empty() ? "" : accountId(accountsDir(), g_user);
    g_mayUse.clear();
    for (const auto &t : kToolInfo) {
        std::string why;
        if (needsKey(t.name)) g_mayUse[t.name] = mayUse(t.name, why);
    }
}

// Background work: one thread, a queue of jobs.
std::mutex g_jobsMutex;
std::condition_variable g_jobsCv;
std::vector<std::function<void()>> g_jobs;
std::atomic<int> g_jobsActive{0};
std::atomic<bool> g_quit{false};
std::thread g_worker;

void post(std::function<void()> job) {
    {
        std::lock_guard<std::mutex> lock(g_jobsMutex);
        g_jobs.push_back(std::move(job));
    }
    g_jobsCv.notify_one();
}

void workerLoop() {
    while (true) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(g_jobsMutex);
            g_jobsCv.wait(lock, [] { return g_quit || !g_jobs.empty(); });
            if (g_quit) return;
            job = std::move(g_jobs.front());
            g_jobs.erase(g_jobs.begin());
            g_jobsActive++;
        }
        job();
        g_jobsActive--;
    }
}

// What is installed (catberry -v) and the vskm plugins.
void loadInstalled() {
    std::string out;
    capture({catberryExe(), "-v"}, out);
    auto versions = parseVersionsOutput(out);
    std::string vskm;
    if (!kWindows && versions.count("vskm")) capture({catberryExe(), "vskm", "-list"}, vskm);
    std::lock_guard<std::mutex> lock(g_data.m);
    g_data.launcherVersion = versions.count("catberry") ? versions["catberry"] : "";
    versions.erase("catberry");
    g_data.installed = versions;
    g_data.vskmList = vskm;
}

void loadImage(const std::string &url) {
    if (url.empty()) return;
    {
        std::lock_guard<std::mutex> lock(g_data.m);
        if (g_data.images.count(url)) return;
        g_data.images[url];  // reserve: loading
    }
    fs::path file = cacheDir() / hashName(url);
    if (!fs::exists(file)) fetch(url, file);
    std::string bytes = readFile(file);
    int w = 0, h = 0, n = 0;
    unsigned char *px = bytes.empty() ? nullptr
                                      : stbi_load_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()),
                                                              int(bytes.size()), &w, &h, &n, 4);
    std::lock_guard<std::mutex> lock(g_data.m);
    auto &img = g_data.images[url];
    if (!px) {
        img.failed = true;
        return;
    }
    // Big wallpapers are shrunk (every 2nd pixel) until they're at most 1600 wide.
    std::vector<unsigned char> rgba(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    while (w > 1600) {
        int nw = w / 2, nh = h / 2;
        std::vector<unsigned char> half(size_t(nw) * size_t(nh) * 4);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++)
                for (int c = 0; c < 4; c++) half[(size_t(y) * nw + x) * 4 + c] = rgba[(size_t(y * 2) * w + x * 2) * 4 + c];
        rgba.swap(half);
        w = nw;
        h = nh;
    }
    img.rgba = std::move(rgba);
    img.w = w;
    img.h = h;
}

// Releases (cached; from GitHub at most hourly unless `force`) and creators.
void loadOnline(bool force) {
    fs::path rel = cacheDir() / "releases.json";
    std::error_code ec;
    bool fresh = fs::exists(rel) &&
                 std::chrono::duration_cast<std::chrono::minutes>(fs::file_time_type::clock::now() -
                                                                  fs::last_write_time(rel, ec))
                         .count() < 60;
    bool offline = false;
    if (force || !fresh) offline = !fetch(kReleasesApi, rel);
    std::vector<GuiRelease> releases;
    parseReleaseList(readFile(rel), releases);

    fs::path cr = cacheDir() / "creators.json";
    // CATBERRY_GUI_CREATORS=file: a local creators.json (for checking an edit before it's on main).
    const char *localCreators = std::getenv("CATBERRY_GUI_CREATORS");
    if (localCreators) cr = localCreators;
    bool creatorsOk = localCreators ? fs::exists(cr) : (fetch(kCreatorsUrl, cr) || fs::exists(cr));
    std::vector<GuiCreator> creators;
    bool parsed = creatorsOk && parseCreators(readFile(cr), creators);

    std::time_t now = std::time(nullptr);
    char at[16];
    std::strftime(at, sizeof at, "%H:%M", std::localtime(&now));
    {
        std::lock_guard<std::mutex> lock(g_data.m);
        if (!releases.empty() || g_data.releases.empty()) g_data.releases = releases;
        g_data.offline = offline;
        if (parsed) g_data.creators = creators;
        g_data.creatorsFailed = !parsed && g_data.creators.empty();
        if (!offline) g_data.releasesChecked = at;
        g_data.loadedOnce = true;
    }
    for (const auto &c : creators) {
        if (!c.song.empty()) {  // downloaded once, then played from the cache
            fs::path file = cacheDir() / hashName(c.song);
            if (fs::exists(file) || fetch(c.song, file)) {
                std::lock_guard<std::mutex> lock(g_data.m);
                g_data.songs[c.song] = file.string();
            }
        }
        loadImage(c.avatar);
        loadImage(c.wallpaper);
    }
}

void refresh(bool force) {
    post([] { loadInstalled(); });
    post([force] { loadOnline(force); });
}

// ------------------------------------------------------------------ commands

void runCatberry(const std::vector<std::string> &args) {
    if (g_run.running()) return;
    std::vector<std::string> argv{catberryExe()};
    argv.insert(argv.end(), args.begin(), args.end());
    g_running = "catberry";
    for (const auto &a : args) g_running += " " + a;
    g_answeredAt = std::string::npos;
    g_message.clear();
    if (!g_run.start(argv)) g_message = "Couldn't start catberry.";
    g_showLog = true;
}

void runDetached(const std::vector<std::string> &args) {
    std::vector<std::string> argv{catberryExe()};
    argv.insert(argv.end(), args.begin(), args.end());
    if (!startDetached(argv)) g_message = "Couldn't start " + args[0] + ".";
}

// ------------------------------------------------------------------ drawing helpers

float S(float v) { return v * g_scale; }

void heading(const char *text, float size) {
    ImGui::PushFont(nullptr, S(size));
    ImGui::TextUnformatted(titled(text).c_str());
    ImGui::PopFont();
}

bool beginCard(const char *id, float height = 0.f) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCard);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(14));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {S(16), S(14)});
    bool open = ImGui::BeginChild(id, {0, height}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    return open;
}

void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void badge(const char *label, ImVec4 color) {
    std::string t = titled(label);
    const char *text = t.c_str();
    ImVec2 size = ImGui::CalcTextSize(text);
    ImVec2 pad{S(8), S(3)};
    ImVec2 p = ImGui::GetCursorScreenPos();
    auto *dl = ImGui::GetWindowDrawList();
    ImVec4 bg = color;
    bg.w = 0.18f;
    dl->AddRectFilled(p, {p.x + size.x + pad.x * 2, p.y + size.y + pad.y * 2}, ImGui::GetColorU32(bg), S(6));
    dl->AddText({p.x + pad.x, p.y + pad.y}, ImGui::GetColorU32(color), text);
    ImGui::Dummy({size.x + pad.x * 2, size.y + pad.y * 2});
}

bool SmallButtonT(const char *label) { return ImGui::SmallButton(titled(label).c_str()); }

// Put the next button on this line if it fits, else on the next one.
void flow(const char *label) {
    float w = ImGui::CalcTextSize(titled(label).c_str(), nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2;
    float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + w <= right) ImGui::SameLine();
}

bool accentButton(const char *label, bool enabled = true) {
    ImGui::BeginDisabled(!enabled);
    ImGui::PushStyleColor(ImGuiCol_Button, kBerry);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.80f, 0.66f, 1.f, 1.f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.62f, 0.45f, 0.92f, 1.f});
    ImGui::PushStyleColor(ImGuiCol_Text, kNight);
    bool pressed = ImGui::Button(titled(label).c_str());
    ImGui::PopStyleColor(4);
    ImGui::EndDisabled();
    return pressed;
}

bool plainButton(const char *label, bool enabled = true) {
    ImGui::BeginDisabled(!enabled);
    bool pressed = ImGui::Button(titled(label).c_str());
    ImGui::EndDisabled();
    return pressed;
}

void offlineBanner(bool offline) {
    if (!offline) return;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{0.45f, 0.22f, 0.10f, 0.55f});
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(10));
    ImGui::BeginChild("offline", {0, 0}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::TextColored(ImVec4{1.f, 0.75f, 0.6f, 1.f}, "%s", titled("Couldn't reach GitHub. Showing what was saved last time.").c_str());
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

// Textures are made on the UI thread (graphics APIs want that).
ImTextureID texture(const std::string &url, int *w = nullptr, int *h = nullptr) {
    std::lock_guard<std::mutex> lock(g_data.m);
    auto it = g_data.images.find(url);
    if (it == g_data.images.end() || it->second.failed) return 0;
    auto &img = it->second;
    if (!img.tex && !img.rgba.empty()) {
        img.tex = platformTexture(img.rgba.data(), img.w, img.h);
        img.rgba.clear();
        img.rgba.shrink_to_fit();
    }
    if (w) *w = img.w;
    if (h) *h = img.h;
    return img.tex;
}

// ------------------------------------------------------------------ tabs

void drawDashboard() {
    std::vector<GuiRelease> releases;
    std::map<std::string, std::string> installed;
    std::string launcher, checked;
    bool offline;
    {
        std::lock_guard<std::mutex> lock(g_data.m);
        releases = g_data.releases;
        installed = g_data.installed;
        launcher = g_data.launcherVersion;
        offline = g_data.offline;
        checked = g_data.releasesChecked;
    }
    heading("catberry", 34);
    ImGui::TextColored(kMuted, "Launcher %s", launcher.empty() ? "?" : launcher.c_str());
    ImGui::Spacing();
    offlineBanner(offline);

    // Updates.
    if (beginCard("updates")) {
        heading("Updates", 22);
        std::vector<std::string> outdated;
        auto launcherRow = versionRow(launcher, publishedVersions(releases, "catberry"));
        if (launcherRow.updatable) outdated.push_back("catberry " + launcherRow.installed + " -> " + launcherRow.newest);
        for (const auto &t : kToolInfo) {
            if (!toolOnPlatform(t.name, kWindows) || !installed.count(t.name)) continue;
            auto row = versionRow(installed[t.name], publishedVersions(releases, t.name));
            if (row.updatable) outdated.push_back(std::string(t.title) + " " + row.installed + " -> " + row.newest);
        }
        if (releases.empty()) ImGui::TextColored(kMuted, "%s", titled("No release list yet.").c_str());
        else if (outdated.empty()) ImGui::TextColored(kLeaf, "%s", titled("Everything is up to date.").c_str());
        else
            for (const auto &line : outdated) ImGui::BulletText("%s", titled(line).c_str());
        ImGui::Spacing();
        bool busy = g_run.running();
        if (accentButton("Check for updates", g_jobsActive == 0)) refresh(true);
        if (!outdated.empty()) {
            ImGui::SameLine();
            if (accentButton("Update all", !busy)) runCatberry({"update"});
        }
        if (!checked.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(kMuted, "Checked At %s", checked.c_str());
        }
    }
    endCard();
    ImGui::Spacing();

    if (beginCard("installed")) {
        heading("Installed tools", 22);
        int count = 0;
        for (const auto &t : kToolInfo) {
            if (!toolOnPlatform(t.name, kWindows) || !installed.count(t.name)) continue;
            ImGui::Text("%s", titled(t.title).c_str());
            ImGui::SameLine(S(140));
            ImGui::TextColored(kMuted, "%s", installed[t.name].c_str());
            count++;
        }
        if (!count) {
            ImGui::TextColored(kMuted, "%s", titled("None yet.").c_str());
            ImGui::SameLine();
            if (SmallButtonT("Open Tools")) g_tab = Tab::Tools;
        }
    }
    endCard();
    ImGui::Spacing();

    if (beginCard("releases")) {
        heading("Latest releases", 22);
        int shown = 0;
        for (const auto &r : releases) {
            if (shown++ >= 8) break;
            ImGui::PushID(r.tag.c_str());
            if (ImGui::Selectable(r.name.c_str(), false, 0, {ImGui::GetContentRegionAvail().x - S(110), 0}) && !r.url.empty())
                openUrl(r.url);
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SameLine();
            ImGui::TextColored(kMuted, "%s", r.date.c_str());
            ImGui::PopID();
        }
        if (releases.empty()) ImGui::TextColored(kMuted, g_jobsActive ? "Loading..." : "None Found.");
        if (SmallButtonT("All releases")) openUrl(std::string(kRepo) + "/releases");
    }
    endCard();
}

// An account on this PC: log in, or make one. Fills the whole window.
void drawLogin() {
    using namespace std::chrono_literals;
    if (g_login.valid() && g_login.wait_for(0s) == std::future_status::ready) {
        g_loginError = g_login.get();
        if (g_loginError.empty()) {
            std::fill(std::begin(g_passField), std::end(g_passField), '\0');
            std::fill(std::begin(g_againField), std::end(g_againField), '\0');
            loadAccount();
            return;
        }
    }
    const bool busy = g_login.valid();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float width = std::min(S(420), avail.x);
    ImGui::SetCursorPos({ImGui::GetCursorPosX() + (avail.x - width) * 0.5f, std::max(S(20), avail.y * 0.14f)});
    ImGui::BeginChild("login", {width, 0}, ImGuiChildFlags_AutoResizeY);
    ImGui::PushStyleColor(ImGuiCol_Text, kBerry);
    heading("Catberry", 38);
    ImGui::PopStyleColor();
    ImGui::Spacing();
    if (beginCard("loginCard")) {
        heading(g_registering ? "Create an account" : "Log in", 24);
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(kMuted, "%s", g_registering ? "The account is kept on this PC only. There is no way to reset a forgotten password."
                                                      : "Your Chablis account works here too.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        bool enter = false;
        ImGui::BeginDisabled(busy);
        auto field = [&](const char *label, const char *id, char *buffer, size_t size, bool hidden) {
            ImGui::TextUnformatted(label);
            ImGui::SetNextItemWidth(-1);
            enter |= ImGui::InputText(id, buffer, size, ImGuiInputTextFlags_EnterReturnsTrue | (hidden ? ImGuiInputTextFlags_Password : 0));
        };
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(1);
        field("Username", "##name", g_nameField, sizeof g_nameField, false);
        field("Password", "##pass", g_passField, sizeof g_passField, true);
        if (g_registering) field("Password Again", "##again", g_againField, sizeof g_againField, true);
        ImGui::EndDisabled();
        if (!g_loginError.empty()) {
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextColored(ImVec4{1.f, 0.45f, 0.45f, 1.f}, "%s", g_loginError.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::Spacing();
        const bool filled = g_nameField[0] && g_passField[0];
        if ((accentButton(busy ? "One moment..." : g_registering ? "Create account" : "Log in", filled && !busy) || (enter && filled)) && !busy) {
            g_loginError.clear();
            if (g_registering && std::string(g_passField) != g_againField) g_loginError = "The passwords don't match.";
            else
                g_login = std::async(std::launch::async, [name = std::string(g_nameField), pass = std::string(g_passField), make = g_registering] {
                    std::string error;
                    if (make && !registerAccount(accountsDir(), name, pass, error)) return error;
                    if (!loginAccount(accountsDir(), name, pass, error)) return error;
                    return std::string();
                });
        }
        ImGui::SameLine();
        if (plainButton(g_registering ? "I have an account" : "Create an account", !busy)) {
            g_registering = !g_registering;
            g_loginError.clear();
        }
    }
    endCard();
    ImGui::Spacing();
    if (SmallButtonT("Continue without an account")) g_guest = true;
    ImGui::TextColored(kMuted, "%s", "Chablis and Olive need an account and a key.");
    ImGui::EndChild();
}

// On the card of a tool that needs a key and has none.
void drawLocked(const char *tool) {
    if (g_user.empty()) {
        ImGui::TextColored(kWarn, "%s", "Needs an account and a key.");
        if (accentButton("Log in")) g_guest = false;
        return;
    }
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(kWarn, "%s", "Needs a key. Send CatDesu your account to get one:");
    ImGui::PopTextWrapPos();
    ImGui::TextUnformatted(g_id.c_str());
    ImGui::SameLine();
    if (SmallButtonT("Copy")) ImGui::SetClipboardText(g_id.c_str());
    ImGui::SetNextItemWidth(-S(120));
    bool enter = ImGui::InputTextWithHint("##key", "Paste the key", g_keyField, sizeof g_keyField, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (accentButton("Activate", g_keyField[0] != 0) || (enter && g_keyField[0])) {
        std::string opened;
        g_keyOk = activateKey(g_keyField, opened, g_keyMessage);
        if (g_keyOk) {
            g_keyMessage = opened + " is unlocked.";
            g_keyField[0] = 0;
            loadAccount();
        }
    }
    if (!g_keyMessage.empty()) {
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(g_keyOk ? kLeaf : ImVec4{1.f, 0.45f, 0.45f, 1.f}, "%s", g_keyMessage.c_str());
        ImGui::PopTextWrapPos();
    }
    (void)tool;
}

// The loading bar of the running command, if it has one.
void drawProgress() {
    if (!g_run.running()) return;
    const Progress p = latestProgress(g_run.output());
    if (!p.any) return;
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kBerry);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4{0.16f, 0.14f, 0.24f, 1.f});
    ImGui::TextUnformatted(titled(p.what).c_str());
    if (p.percent >= 0) {
        ImGui::SameLine();
        ImGui::TextColored(kMuted, "%d%%", p.percent);
    }
    // Not known how far: a bar that moves.
    ImGui::ProgressBar(p.percent >= 0 ? float(p.percent) / 100.f : -1.f * float(ImGui::GetTime()), {-1, S(10)}, "");
    ImGui::PopStyleColor(2);
}

void drawTools() {
    std::vector<GuiRelease> releases;
    std::map<std::string, std::string> installed;
    std::string vskmList;
    bool offline;
    {
        std::lock_guard<std::mutex> lock(g_data.m);
        releases = g_data.releases;
        installed = g_data.installed;
        vskmList = g_data.vskmList;
        offline = g_data.offline;
    }
    heading("Tools", 30);
    ImGui::Spacing();
    offlineBanner(offline);
    bool busy = g_run.running();

    float avail = ImGui::GetContentRegionAvail().x;
    int columns = avail > S(820) ? 2 : 1;
    if (ImGui::BeginTable("tools", columns, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX, {0, 0})) {
        for (const auto &t : kToolInfo) {
            if (!toolOnPlatform(t.name, kWindows)) continue;
            ImGui::TableNextColumn();
            ImGui::PushID(t.name);
            bool have = installed.count(t.name) > 0;
            auto row = versionRow(have ? installed[t.name] : "", publishedVersions(releases, t.name));
            if (beginCard("card")) {
                heading(t.title, 22);
                ImGui::SameLine();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + S(4));
                if (!have) badge("not installed", kMuted);
                else if (row.updatable) badge(("update: " + row.newest).c_str(), kWarn);
                else badge(("installed " + row.installed).c_str(), kLeaf);
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextColored(kMuted, "%s", titled(t.what).c_str());
                ImGui::PopTextWrapPos();
                ImGui::Spacing();
                const bool locked = g_mayUse.count(t.name) && !g_mayUse[t.name];
                if (locked) {
                    drawLocked(t.name);
                    if (have && plainButton("Remove", !busy)) runCatberry({"uninstall", t.name});
                } else if (!have) {
                    if (accentButton("Install", !busy)) runCatberry({"install", t.name});
                } else {
                    bool first = true;
                    auto next = [&](const char *label) {
                        if (!first) flow(label);
                        first = false;
                    };
                    for (const auto &a : toolActions(t.name, kWindows, vskmList)) {
                        next(a.label.c_str());
                        bool pressed = a.detached ? accentButton(a.label.c_str()) : plainButton(a.label.c_str(), !busy);
                        if (pressed) {
                            if (a.detached) runDetached(a.args);
                            else runCatberry(a.args);
                        }
                    }
                    if (row.updatable) {
                        next("Update");
                        if (accentButton("Update", !busy)) runCatberry({"update", t.name});
                    }
                    next("Remove");
                    if (plainButton("Remove", !busy)) runCatberry({"uninstall", t.name});
                    next("Readme");
                    if (SmallButtonT("Readme")) openUrl(std::string(kRepo) + "/tree/" + (std::string(t.name) == "roofce" ? "roof-carton-engine" : t.name) + "#readme");
                    if (std::string(t.name) == "olive") {
                        ImGui::SetNextItemWidth(-1);
                        ImGui::InputTextWithHint("##folder", "Your Larp folder, for example /home/you/Larp", g_folderField, sizeof g_folderField);
                        if (plainButton("Use this folder", !busy && g_folderField[0])) runCatberry({"olive", "use", g_folderField});
                        flow("Build Olive into it");
                        if (plainButton("Build Olive into it", !busy && g_folderField[0])) runCatberry({"olive", "build", g_folderField});
                    }
                }
            }
            endCard();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

// An image scaled to cover a rectangle (cropped, centred), with rounded corners.
void coverImage(ImDrawList *dl, ImTextureID tex, int w, int h, ImVec2 a, ImVec2 b, float rounding) {
    float rw = b.x - a.x, rh = b.y - a.y;
    float s = std::max(rw / float(w), rh / float(h));
    float uw = rw / (float(w) * s), uh = rh / (float(h) * s);
    ImVec2 uv0{(1.f - uw) * 0.5f, (1.f - uh) * 0.5f}, uv1{uv0.x + uw, uv0.y + uh};
    dl->AddImageRounded(tex, a, b, uv0, uv1, IM_COL32_WHITE, rounding);
}

int g_creator = 0;  // which profile Creators shows (arrows switch when there are several)

// Creators, in the style of profile pages like guns.lol: the creator's
// wallpaper fills the whole window (drawn here, under the tab list too),
// dimmed, with a soft vignette.
void drawCreatorsBackdrop() {
    GuiCreator c;
    {
        std::lock_guard<std::mutex> lock(g_data.m);
        if (g_data.creators.empty()) return;
        g_creator = std::clamp(g_creator, 0, int(g_data.creators.size()) - 1);
        c = g_data.creators[g_creator];
    }
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImVec2 a = vp->WorkPos, b{a.x + vp->WorkSize.x, a.y + vp->WorkSize.y};
    auto *dl = ImGui::GetWindowDrawList();
    int ww = 0, wh = 0;
    if (ImTextureID wall = texture(c.wallpaper, &ww, &wh)) coverImage(dl, wall, ww, wh, a, b, 0);
    dl->AddRectFilled(a, b, IM_COL32(12, 10, 20, 135));
    float edge = (b.y - a.y) * 0.35f;
    dl->AddRectFilledMultiColor(a, {b.x, a.y + edge}, IM_COL32(8, 6, 14, 200), IM_COL32(8, 6, 14, 200), IM_COL32(8, 6, 14, 0), IM_COL32(8, 6, 14, 0));
    dl->AddRectFilledMultiColor({a.x, b.y - edge}, b, IM_COL32(8, 6, 14, 0), IM_COL32(8, 6, 14, 0), IM_COL32(8, 6, 14, 220), IM_COL32(8, 6, 14, 220));
    // The tab list: a dark glass strip so it stays readable.
    dl->AddRectFilled(a, {a.x + S(216), b.y}, IM_COL32(10, 8, 18, 150));
}

// Text centred in the current column.
void centeredText(const char *text, ImVec4 color, float wrap = 0.f) {
    float avail = ImGui::GetContentRegionAvail().x;
    if (wrap > 0.f) {
        float w = std::min(wrap, ImGui::CalcTextSize(text, nullptr, false, wrap).x);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (avail - w) * 0.5f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w + 1.f);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        return;
    }
    float w = ImGui::CalcTextSize(text).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (avail - w) * 0.5f));
    ImGui::TextColored(color, "%s", text);
}

void drawCreators() {
    std::vector<GuiCreator> creators;
    bool failed, offline;
    {
        std::lock_guard<std::mutex> lock(g_data.m);
        creators = g_data.creators;
        failed = g_data.creatorsFailed;
        offline = g_data.offline;
    }
    offlineBanner(offline);
    if (creators.empty()) {
        heading("Creators", 30);
        ImGui::TextColored(kMuted, "%s", titled(failed ? "Couldn't reach GitHub. Try Check for updates on the Dashboard." : "Loading profiles...").c_str());
        return;
    }
    g_creator = std::clamp(g_creator, 0, int(creators.size()) - 1);
    const GuiCreator &c = creators[g_creator];
    auto *dl = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x, height = ImGui::GetContentRegionAvail().y;
    float t = float(ImGui::GetTime());
    ImU32 berry = ImGui::GetColorU32(kBerry);

    // How tall the profile is, to centre it (the song bar sits at the bottom).
    float av = S(150), barH = S(64);
    float nameH = S(46), lineH = ImGui::GetTextLineHeightWithSpacing();
    float block = av + S(22) + nameH + lineH * 3.2f + S(56);
    float top = std::max(S(20), (height - barH - S(30) - block) * 0.5f);

    // Avatar: a soft glow that breathes, then the picture in a ring.
    ImVec2 ac{origin.x + width * 0.5f, origin.y + top + av * 0.5f};
    float pulse = 0.5f + 0.5f * std::sin(t * 1.6f);
    for (int i = 6; i >= 1; i--) dl->AddCircleFilled(ac, av * 0.5f + S(3.f * i + 4.f * pulse), IM_COL32(185, 140, 255, 9 + 4 * (6 - i)), 64);
    int aw = 0, ah = 0;
    if (ImTextureID avatar = texture(c.avatar, &aw, &ah)) dl->AddImageRounded(avatar, {ac.x - av / 2, ac.y - av / 2}, {ac.x + av / 2, ac.y + av / 2}, {0, 0}, {1, 1}, IM_COL32_WHITE, av / 2);
    else dl->AddCircleFilled(ac, av / 2, ImGui::GetColorU32(kCard));
    dl->AddCircle(ac, av / 2, berry, 64, S(3));

    // Name, glowing.
    ImGui::SetCursorScreenPos({origin.x, ac.y + av * 0.5f + S(22)});
    ImGui::PushFont(nullptr, nameH);
    ImVec2 ns = ImGui::CalcTextSize(c.name.c_str());
    ImVec2 np{origin.x + (width - ns.x) * 0.5f, ImGui::GetCursorScreenPos().y};
    for (int dx = -2; dx <= 2; dx++)
        for (int dy = -2; dy <= 2; dy++)
            if (dx || dy) dl->AddText(nullptr, nameH, {np.x + S(dx * 1.5f), np.y + S(dy * 1.5f)}, IM_COL32(185, 140, 255, 26), c.name.c_str());
    dl->AddText(nullptr, nameH, np, IM_COL32_WHITE, c.name.c_str());
    ImGui::Dummy({width, ns.y});
    ImGui::PopFont();
    if (!c.handle.empty()) centeredText(("@" + c.handle).c_str(), ImVec4{0.8f, 0.76f, 0.91f, 1.f});
    ImGui::Dummy({0, S(4)});
    if (!c.bio.empty()) centeredText(c.bio.c_str(), ImVec4{0.93f, 0.91f, 0.98f, 1.f}, std::min(width - S(60), S(560)));
    ImGui::Dummy({0, S(16)});

    // Links: glass pills in a centred row.
    {
        ImGuiStyle &st = ImGui::GetStyle();
        ImVec2 pad{S(18), S(9)};
        float gap = S(10), total = 0;
        for (const auto &l : c.links) total += ImGui::CalcTextSize(titled(l.first).c_str()).x + pad.x * 2;
        total += gap * std::max(0, int(c.links.size()) - 1);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (width - total) * 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, pad);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(20));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, S(1));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{1.f, 1.f, 1.f, 0.08f});
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.73f, 0.55f, 1.f, 0.35f});
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.73f, 0.55f, 1.f, 0.55f});
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{0.73f, 0.55f, 1.f, 0.45f});
        bool first = true;
        for (const auto &l : c.links) {
            if (!first) ImGui::SameLine(0, gap);
            first = false;
            if (ImGui::Button(titled(l.first).c_str())) openUrl(l.second);
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);
        (void)st;
    }

    // Several creators: arrows on the sides.
    if (creators.size() > 1) {
        float y = ac.y - S(16);
        ImGui::SetCursorScreenPos({origin.x + S(8), y});
        if (ImGui::ArrowButton("prev", ImGuiDir_Left)) g_creator = (g_creator + int(creators.size()) - 1) % int(creators.size());
        ImGui::SetCursorScreenPos({origin.x + width - S(40), y});
        if (ImGui::ArrowButton("next", ImGuiDir_Right)) g_creator = (g_creator + 1) % int(creators.size());
    }

    // The song: a glass "now playing" bar at the bottom, with moving bars.
    if (!c.song.empty()) {
        bool muted = songMuted();
        float bw = std::min(width - S(40), S(520));
        ImVec2 ba{origin.x + (width - bw) * 0.5f, origin.y + height - barH - S(20)}, bb{ba.x + bw, ba.y + barH};
        dl->AddRectFilled(ba, bb, IM_COL32(20, 16, 34, 170), S(16));
        dl->AddRect(ba, bb, IM_COL32(185, 140, 255, 90), S(16), 0, S(1.2f));
        // Equalizer: four bars, still when muted.
        for (int i = 0; i < 4; i++) {
            float h = muted ? S(6) : S(8) + S(18) * (0.5f + 0.5f * std::sin(t * (5.f + i * 1.7f) + i * 1.3f));
            float x = ba.x + S(22) + i * S(8);
            dl->AddRectFilled({x, ba.y + barH * 0.5f + S(13) - h}, {x + S(5), ba.y + barH * 0.5f + S(13)}, berry, S(2));
        }
        std::string title = c.songTitle.empty() ? std::string("Song") : c.songTitle;
        ImGui::SetCursorScreenPos({ba.x + S(66), ba.y + S(12)});
        ImGui::TextColored(kMuted, "%s", muted ? "Muted" : "Now Playing");
        ImGui::SetCursorScreenPos({ba.x + S(66), ba.y + S(12) + lineH});
        ImGui::TextUnformatted(title.c_str());
        const char *label = muted ? "Unmute" : "Mute";
        float lw = ImGui::CalcTextSize(label).x + S(28);
        ImGui::SetCursorScreenPos({bb.x - lw - S(16), ba.y + (barH - ImGui::GetFrameHeight()) * 0.5f});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(14));
        if (accentButton(label)) songSetMuted(!muted);
        ImGui::PopStyleVar();
    }
}

void drawLog() {
    std::string out = withoutProgress(g_run.output());
    bool running = g_run.running();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{0.05f, 0.04f, 0.08f, 1.f});
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(10));
    ImGui::BeginChild("log", {0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::TextColored(kBerry, "%s", g_running.c_str());
    ImGui::SameLine();
    if (running) {
        ImGui::TextColored(kMuted, "%s", titled("running...").c_str());
        ImGui::SameLine();
        if (SmallButtonT("Stop")) g_run.stop();
    } else {
        int code = g_run.exitCode();
        ImGui::TextColored(code == 0 ? kLeaf : ImVec4{1.f, 0.45f, 0.45f, 1.f}, code == 0 ? "Done" : "Failed (Exit %d)", code);
        ImGui::SameLine();
        if (SmallButtonT("Hide")) g_showLog = false;
    }
    ImGui::SameLine();
    if (SmallButtonT("Copy")) ImGui::SetClipboardText(out.c_str());
    drawProgress();
    ImGui::Separator();
    ImGui::BeginChild("lines", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::TextUnformatted(out.c_str());
    if (running) ImGui::SetScrollHereY(1.f);
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

// A question from the running command (keep settings? proceed?).
void drawPrompt() {
    bool running = g_run.running();
    std::string out = running ? g_run.output() : std::string();
    Prompt p = detectPrompt(out);
    bool waiting = running && p != Prompt::None && (g_answeredAt == std::string::npos || out.size() > g_answeredAt);
    if (waiting && !ImGui::IsPopupOpen("Question")) ImGui::OpenPopup("Question");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSizeConstraints({S(380), 0}, {S(640), FLT_MAX});
    if (ImGui::BeginPopupModal("Question", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        std::string q = questionText(out, g_answeredAt);
        ImGui::PushTextWrapPos(S(600));
        ImGui::TextUnformatted(q.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        auto answer = [&](const char *text) {
            g_run.write(text);
            g_answeredAt = out.size();
            ImGui::CloseCurrentPopup();
        };
        bool yesDefault = p == Prompt::YesNoDefaultYes;
        if (yesDefault ? accentButton("Yes") : plainButton("Yes")) answer("y\n");
        ImGui::SameLine();
        if (!yesDefault ? accentButton("No") : plainButton("No")) answer("n\n");
        ImGui::SameLine(0, S(24));
        if (SmallButtonT("Stop the command")) {
            g_run.stop();
            ImGui::CloseCurrentPopup();
        }
        if (!waiting) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void navButton(const char *label, Tab tab) {
    bool sel = g_tab == tab;
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.22f});
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.14f});
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.30f});
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0.f, 0.5f});
    ImGui::PushFont(nullptr, S(19));
    if (ImGui::Selectable(titled(label).c_str(), sel, 0, {0, S(44)})) g_tab = tab;
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
}

void theme() {
    auto &st = ImGui::GetStyle();
    st = ImGuiStyle();
    ImGui::StyleColorsDark(&st);
    st.WindowRounding = 0;
    st.FrameRounding = 10;
    st.GrabRounding = 10;
    st.PopupRounding = 12;
    st.ChildRounding = 12;
    st.FramePadding = {14, 8};
    st.ItemSpacing = {10, 9};
    st.WindowPadding = {22, 20};
    st.ScrollbarSize = 12;
    st.ScrollbarRounding = 8;
    st.WindowBorderSize = 0;
    st.PopupBorderSize = 1;
    auto *c = st.Colors;
    c[ImGuiCol_WindowBg] = kNight;
    c[ImGuiCol_ChildBg] = ImVec4{0, 0, 0, 0};
    c[ImGuiCol_PopupBg] = kCard;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4{0, 0, 0, 0.55f};
    c[ImGuiCol_Text] = ImVec4{0.95f, 0.93f, 1.f, 1.f};
    c[ImGuiCol_TextDisabled] = kMuted;
    c[ImGuiCol_Border] = ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.25f};
    c[ImGuiCol_Button] = ImVec4{0.20f, 0.17f, 0.30f, 1.f};
    c[ImGuiCol_ButtonHovered] = ImVec4{0.28f, 0.23f, 0.42f, 1.f};
    c[ImGuiCol_ButtonActive] = ImVec4{0.36f, 0.29f, 0.54f, 1.f};
    c[ImGuiCol_FrameBg] = ImVec4{0.16f, 0.14f, 0.24f, 1.f};
    c[ImGuiCol_Header] = ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.22f};
    c[ImGuiCol_HeaderHovered] = ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.16f};
    c[ImGuiCol_HeaderActive] = ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.30f};
    c[ImGuiCol_Separator] = ImVec4{kBerry.x, kBerry.y, kBerry.z, 0.18f};
    c[ImGuiCol_ScrollbarBg] = ImVec4{0, 0, 0, 0};
    c[ImGuiCol_ScrollbarGrab] = ImVec4{0.30f, 0.26f, 0.42f, 1.f};
    c[ImGuiCol_CheckMark] = kBerry;
    st.ScaleAllSizes(g_scale);
}

} // namespace

void appInit(float scale) {
    g_scale = std::clamp(scale, 0.75f, 3.f);
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    g_font = io.Fonts->AddFontFromMemoryCompressedTTF(roboto_compressed_data, roboto_compressed_size, 17.f * g_scale, &cfg);
    // Arrows and the play sign come from the default font when Roboto lacks them.
    ImFontConfig merge;
    merge.MergeMode = true;
    io.Fonts->AddFontDefault(&merge);
    io.FontDefault = g_font;
    theme();
    if (const char *tab = std::getenv("CATBERRY_GUI_TAB")) {  // open on a tab (for checking the look)
        if (std::string(tab) == "tools") g_tab = Tab::Tools;
        if (std::string(tab) == "creators") g_tab = Tab::Creators;
    }
    loadAccount();
    if (std::getenv("CATBERRY_GUI_GUEST")) g_guest = true;  // past the login screen (for checking the look)
    g_worker = std::thread(workerLoop);
    refresh(false);
}

void appShutdown() {
    songShutdown();
    g_run.stop();
    cancelCaptures();  // a download in progress ends now instead of after its timeout
    g_quit = true;
    g_jobsCv.notify_all();
    if (g_worker.joinable()) g_worker.join();
    std::lock_guard<std::mutex> lock(g_data.m);
    for (auto &[url, img] : g_data.images)
        if (img.tex) platformFreeTexture(img.tex);
    g_data.images.clear();
}

bool appBusy() { return g_login.valid() || g_run.running() || g_jobsActive > 0; }

void appSetMinimized(bool minimized) { g_minimized = minimized; }

void appFrame() {
    // The creator's song: loops while Creators is open (and the window isn't
    // minimized), stops otherwise. Never in screenshot runs (no sound in tests).
    {
        std::string songFile;
        if (g_tab == Tab::Creators && !g_minimized && !std::getenv("CATBERRY_GUI_SHOT") && !std::getenv("CATBERRY_GUI_NOSOUND")) {
            std::lock_guard<std::mutex> lock(g_data.m);
            for (const auto &c : g_data.creators)
                if (!c.song.empty() && g_data.songs.count(c.song)) {
                    songFile = g_data.songs[c.song];
                    break;
                }
        }
        static std::string failed;  // a file that couldn't be played isn't retried every frame
        if (songFile.empty()) songStop();
        else if (songFile != failed && !songPlay(songFile)) failed = songFile;
    }

    // After a command: what's installed may have changed.
    static bool wasRunning = false;
    bool running = g_run.running();
    if (wasRunning && !running) {
        post([] { loadInstalled(); });
        loadAccount();
    }
    wasRunning = running;

    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("catberry", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (g_user.empty() && !g_guest) {
        drawLogin();
        ImGui::End();
        return;
    }
    if (g_tab == Tab::Creators) drawCreatorsBackdrop();

    // Left: the tabs.
    ImGui::BeginChild("nav", {S(200), 0}, ImGuiChildFlags_None);
    ImGui::PushFont(nullptr, S(26));
    ImGui::TextColored(kBerry, "Catberry");
    ImGui::PopFont();
    ImGui::Spacing();
    ImGui::Spacing();
    navButton("  Dashboard", Tab::Dashboard);
    navButton("  Tools", Tab::Tools);
    navButton("  Creators", Tab::Creators);
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - S(130));
    if (g_user.empty()) {
        if (SmallButtonT("Log in")) g_guest = false;
    } else {
        ImGui::TextColored(kMuted, "%s", "Logged In As");
        ImGui::TextUnformatted(g_user.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", g_id.c_str());
        if (SmallButtonT("Log out")) {
            logoutAccount(accountsDir());
            g_guest = false;
            g_keyMessage.clear();
            loadAccount();
        }
    }
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - S(40));
    if (!g_showLog && !g_running.empty()) {
        if (SmallButtonT("Show log")) g_showLog = true;
    } else {
        ImGui::Dummy({0, 0});
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // Right: the tab, and the log under it while there's one to show.
    ImGui::BeginChild("main", {0, 0}, ImGuiChildFlags_None);
    float logH = g_showLog ? std::max(S(170), ImGui::GetContentRegionAvail().y * 0.32f) : 0.f;
    ImGui::BeginChild("tab", {0, -(logH > 0 ? logH + S(10) : 0.f)}, ImGuiChildFlags_None);
    if (!g_message.empty()) ImGui::TextColored(kWarn, "%s", titled(g_message).c_str());
    switch (g_tab) {
        case Tab::Dashboard: drawDashboard(); break;
        case Tab::Tools: drawTools(); break;
        case Tab::Creators: drawCreators(); break;
    }
    ImGui::EndChild();
    if (g_showLog) drawLog();
    ImGui::EndChild();

    drawPrompt();
    ImGui::End();
}
