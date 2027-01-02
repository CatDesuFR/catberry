// The frame: bars, pages, questions, and everything that runs beside the drawing.
#include "state.h"

#include "../src/version.h"

#include <algorithm>
#include <cstring>
#include <thread>
#include <cmath>
#include "imgui_internal.h"

App g;

// ---- jobs ----
static std::vector<std::unique_ptr<Job>> g_jobs;
static std::string g_toast;
static bool g_toastBad = false;
static Clock::time_point g_toastUntil, g_tick, g_runTick;
static std::vector<Ask> g_asks;
static bool g_askNew = false, g_close = false;
static std::map<fs::path, fs::file_time_type> g_times;

void work(const std::string &name, std::function<Then(const Report &)> what, bool big) {
    if (working(name)) return;
    auto job = std::make_unique<Job>();
    job->name = name, job->big = big, job->progress = std::make_shared<Progress>();
    auto at = job->progress;
    Report r;
    r.say = [at](const std::string &t) { std::lock_guard<std::mutex> hold(at->lock); at->text = t, at->done = at->all = 0; };
    r.progress = [at](uint64_t done, uint64_t all) { std::lock_guard<std::mutex> hold(at->lock); at->done = done, at->all = all; };
    r.stopped = [at] { return at->stop.load(); };
    job->result = std::async(std::launch::async, [what, r, at]() -> Then {
        try {
            return what(r);
        } catch (const std::exception &e) {
            const std::string why = e.what();
            if (at->stop) return [] { toast("Stopped. What was downloaded is kept for the next try."); };
            return [why] { toast(why, true); };
        }
    });
    g_jobs.push_back(std::move(job));
}
bool working(const std::string &name) { return std::any_of(g_jobs.begin(), g_jobs.end(), [&](auto &j) { return j->name == name; }); }
bool installing() { return std::any_of(g_jobs.begin(), g_jobs.end(), [](auto &j) { return j->big; }); }

static void collect() {
    for (size_t i = 0; i < g_jobs.size();) {
        if (g_jobs[i]->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) { i++; continue; }
        const Then then = g_jobs[i]->result.get();
        g_jobs.erase(g_jobs.begin() + long(i));
        try {
            if (then) then();
        } catch (const std::exception &e) { toast(e.what(), true); }
    }
}

void toast(const std::string &text, bool bad) {
    g_toast = text, g_toastBad = bad;
    g_toastUntil = Clock::now() + std::chrono::seconds(bad ? 11 : 5);
}
void ask(Ask a) { g_asks.push_back(std::move(a)), g_askNew = g_asks.size() == 1 || g_askNew; }
void pick(Pick what, const std::string &title, const std::string &kind, const std::vector<std::string> &endings,
          std::function<void(const std::vector<fs::path> &)> then, const std::string &name) {
    work("dialog", [=](const Report &) -> Then {
        const auto files = choose(what, title, kind, endings, name);
        if (files.empty()) return {};
        return [=] { then(files); };
    });
}

// ---- what is kept ----
static bool same(const Config &a, const Config &b) {
    return a.game == b.game && a.start.seriesS == b.start.seriesS && a.start.skipIntro == b.start.skipIntro && a.moreText == b.moreText && a.theme == b.theme &&
           a.layout == b.layout && a.slot == b.slot && a.licencesSeen == b.licencesSeen && a.minimise == b.minimise;
}
bool dirty() { return g.settings && g.state && (g.settings->changed() || g.state->changed() || !same(g.config, g.saved)); }
std::string titleId() { return g.haveGame && !g.game.id.empty() ? g.game.id : "00000000"; }
Setup setupNow() { return currentSetup(g.config, *g.settings, *g.state); }

static std::vector<fs::path> settingFiles() {
    const fs::path d = g.paths.data / titleId();
    return {d / "settings.ini", d / "menu_style.ini", g.paths.controls(), g.paths.state()};
}
static std::map<fs::path, fs::file_time_type> times() {
    std::map<fs::path, fs::file_time_type> out;
    std::error_code ec;
    for (auto &f : settingFiles()) if (const auto t = fs::last_write_time(f, ec); !ec) out[f] = t;
    return out;
}

void rescan() {
    g.packs = scanPacks(g.paths.packs()), g.packsRead++;
    if (g.state) g.resolved = resolve(g.packs.mods, *g.state);
}
void reload() {
    g.trouble.clear(), g.troubleFiles.clear();
    g_times = times();
    try {
        g.settings = std::make_unique<GameSettings>(g.paths, titleId());
        g.before = g.settings->all();
    } catch (const std::exception &e) {
        g.trouble = e.what();
        const auto f = settingFiles();
        const Lines::Kind kinds[] = {Lines::Settings, Lines::Menu, Lines::Controls};
        for (size_t i = 0; i < 3; i++) try { Lines(kinds[i], f[i]); } catch (const std::exception &) { g.troubleFiles.push_back(f[i]); }
    }
    try {
        g.state = std::make_unique<State>(g.paths.state());
    } catch (const std::exception &e) {
        g.trouble = e.what(), g.troubleFiles.push_back(g.paths.state());
    }
    g.engine = engineVersion(g.paths);
    g.slots = slots(g.paths);
    rescan();
}
void discard() {
    g.config = g.saved;
    findGame();
    reload();
}
bool save() {
    if (!g.settings || !g.state) return false;
    try {
        if (g.settings->changed()) {
            // The game's F10 may have written since: only what changed here goes over it.
            if (g.settings->outside()) {
                const Values want = g.settings->all();
                auto fresh = std::make_unique<GameSettings>(g.paths, titleId());
                Values now = fresh->all();
                for (auto &[k, v] : want) if (!g.before.count(k) || g.before[k] != v) now[k] = v;
                for (auto &[k, v] : g.before) if (!want.count(k)) now.erase(k);
                fresh->put(now, true, true);
                g.settings = std::move(fresh);
            }
            g.settings->save();
            g.settings = std::make_unique<GameSettings>(g.paths, titleId());
            g.before = g.settings->all();
        }
        if (g.state->changed()) g.state->save();
        if (!same(g.config, g.saved)) g.config = g.saved = saveConfig(g.paths, g.config);
        g_times = times();
        return true;
    } catch (const std::exception &e) {
        toast(e.what(), true);
        if (!g.settings) reload();
        return false;
    }
}

void findGame() {
    g.haveGame = false, g.gameProblem.clear();
    if (g.config.game.empty()) return;
    try {
        g.game = readGame(path8(g.config.game));
        g.haveGame = true;
    } catch (const std::exception &e) {
        g.gameProblem = e.what();
    }
}
static void useGame(const Game &found) {
    // Settings belong to a game: what is not saved yet is saved for the one before.
    if (dirty() && !save()) return;
    g.config.game = text(found.dir);
    findGame();
    save(), reload();
    toast(found.title + " is chosen.");
}
void chooseGame() {
    pick(Pick::Folder, "Choose the folder of your game", "", {}, [](const std::vector<fs::path> &f) {
        try { useGame(readGame(f[0])); } catch (const std::exception &e) { toast(e.what(), true); }
    });
}
void searchGames() {
    work("search", [](const Report &) -> Then {
        auto found = std::make_shared<std::vector<Game>>(findGames());
        return [found] {
            if (found->empty()) return toast("No game was found in the usual places. Choose its folder yourself.", true);
            if (found->size() == 1) return useGame(found->front());
            auto chosen = std::make_shared<int>(0);
            Ask a;
            a.title = "More than one was found", a.yes = "Use this one";
            a.body = [found, chosen] {
                for (size_t i = 0; i < found->size(); i++) {
                    if (ImGui::RadioButton(((*found)[i].title + "##" + std::to_string(i)).c_str(), *chosen == int(i))) *chosen = int(i);
                    small(text((*found)[i].dir));
                }
            };
            a.then = [found, chosen](const std::string &) { useGame((*found)[size_t(*chosen)]); };
            ask(a);
        };
    });
}

std::string ownPackId(const std::string &base) {
    const std::string id = "my." + slug(base);
    std::error_code ec;
    if (!fs::exists(g.paths.packs() / path8(id), ec)) return id;
    for (int n = 2;; n++) if (!fs::exists(g.paths.packs() / path8(id + "-" + std::to_string(n)), ec)) return id + "-" + std::to_string(n);
}

// ---- installing and playing ----
static std::vector<const MakerFiles *> wantedFiles() {
    std::vector<const MakerFiles *> out;
    for (auto &m : makerFiles()) if (wanted(m, g.card) && !has(g.paths, m)) out.push_back(&m);
    return out;
}
static void checkNeedsSoon() {
#ifdef _WIN32
    g.needs = checkNeeds(g.paths), g.needsKnown = true;
#else
    if (!engineReady(g.paths)) { g.needsKnown = false; return; }
    work("needs", [p = g.paths](const Report &) -> Then {
        const Needs n = checkNeeds(p);
        return [n] { g.needs = n, g.needsKnown = true; };
    });
#endif
}
static void startInstall() {
    work("install", [p = g.paths, files = wantedFiles()](const Report &r) -> Then {
        if (!engineReady(p)) installEngine(p, r);
        for (auto *m : files) install(p, *m, r);
        std::string note;
#ifndef _WIN32
        const Needs n = checkNeeds(p);
        if (!n.ready() || !n.programs.empty()) note = installNeeds(p, n, r);
#endif
        return [note] {
            reload(), checkNeedsSoon();
            toast(note.empty() ? "Everything is installed." : note, false);
        };
    }, true);
}
void installAll() {
    if (installing()) return;
    if (g.running) return toast("Close the game first.", true);
    if (g.config.licencesSeen || wantedFiles().empty()) return startInstall();
    Ask a;
    a.title = "Before the first download", a.yes = "Accept and install";
    uint64_t bytes = engineReady(g.paths) ? 0 : engineFile().size;
    for (auto *m : wantedFiles()) bytes += size(*m);
    a.text = "Olive gets its engine from its own release page, and the files for your graphics card from the companies that make them. Those come under their own licences. About " +
             sizeText(bytes) + (g.needsKnown || engineReady(g.paths) ? "." : ", and up to 600 MB more when this PC has no Proton yet.");
    a.body = [] {
        for (auto *m : wantedFiles()) {
            if (!ImGui::TreeNode(m->id, "%s: %s", m->maker, m->what)) continue;
            static std::map<std::string, std::string> texts;
            auto &t = texts[m->licence];
            if (t.empty()) t = licenceText(m->licence);
            ImGui::BeginChild(m->id, {0, px(220)}, ImGuiChildFlags_Borders);
            small(t);
            ImGui::EndChild();
            ImGui::TreePop();
        }
    };
    a.then = [](const std::string &) {
        g.config.licencesSeen = g.saved.licencesSeen = true;
        try { g.saved = saveConfig(g.paths, g.saved); } catch (const std::exception &e) { return toast(e.what(), true); }
        startInstall();
    };
    ask(a);
}
bool ready(std::string &missing) {
    if (g.engine != kVersion) missing = g.engine.empty() ? "Install" : g.engine == "damaged" ? "Repair" : "Update";
    else if (g.needsKnown && !g.needs.ready()) missing = "Install";
    else if (!g.haveGame) missing = "Choose game";
    else return true;
    return false;
}
void play() {
    if (g.running || installing()) return;
    if (dirty() && !save()) return;
    try {
        g.child = std::make_unique<Child>(gameStart(g.paths, g.game, g.config.start));
        g.running = true, g.mayLoad = g.state->flag("allow_inject", false);
        g_runTick = Clock::now() + std::chrono::seconds(20);
        toast(g.game.title + " is starting. This can take a few minutes the first time.");
        if (g.config.minimise) platformMinimise();
    } catch (const std::exception &e) {
        toast(e.what(), true);
    }
}
static void watch() {
    const auto now = Clock::now();
    if (g.child && !g.child->running()) {
        const int code = g.child->exitCode();
        g.child.reset(), g.running = false, g.mayLoad = false;
        const std::string why = whyEnded(g.paths, code);
        toast(why.empty() ? "The game was closed." : why, !why.empty());
        if (!dirty()) reload();
    }
    if (now < g_tick) return;
    g_tick = now + std::chrono::seconds(2);
    if (!g.child && now > g_runTick) g.running = gameRunning(), g_runTick = now + std::chrono::seconds(6);
    // Changed from outside (F10 in the game, the command): show it.
    if (!g.trouble.empty() || dirty() || installing() || ImGui::IsAnyItemActive()) return;
    if (times() != g_times) reload();
}

// ---- pages ----
const std::vector<PageInfo> &allPages() {
    static const std::vector<PageInfo> list = {
        {"play", "Play", "Your game, and what it needs.", Icon::Play, pagePlay},
        {"slots", "Slots", "Keep everything as it is now under a name, and go back to it.", Icon::Layers, pageSlots},
        {"skies", "Skies", "The sky over the game's world.", Icon::Picture, pageSkies},
        {"sounds", "Sounds", "Your own sounds in place of the game's.", Icon::Speaker, pageSounds},
        {"mods", "Mods", "Packs that change the game. The last one in the list wins.", Icon::Blocks, pageMods},
        {"graphics", "Graphics", "Presets, the frame limit and every setting of the picture.", Icon::Sliders, pageGraphics},
        {"controls", "Controls", "Keys, mouse and controller.", Icon::Keys, pageControls},
        {"ingame", "In-game", "How the game itself looks: pointer, colours, F10 menu, intro.", Icon::Eye, pageInGame},
        {"saves", "Saves", "Copies of your progress, and saving by itself.", Icon::Disk, pageSaves},
        {"share", "Share", "Give your setup to a friend, or look at one you were given.", Icon::Link, pageShare},
        {"look", "Look", "How Olive itself looks.", Icon::Drop, pageLook},
        {"about", "About", "Version, licences and folders.", Icon::Info, pageAbout}};
    return list;
}
std::vector<const PageInfo *> orderedPages(bool withHidden) {
    std::vector<const PageInfo *> out;
    auto add = [&](const PageInfo &p) {
        if (std::find(out.begin(), out.end(), &p) != out.end()) return;
        const auto &h = g.config.layout.hidden;
        // Play and Look always stay: the way back.
        if (!withHidden && std::strcmp(p.id, "play") && std::strcmp(p.id, "look") && std::find(h.begin(), h.end(), p.id) != h.end()) return;
        out.push_back(&p);
    };
    for (auto &id : g.config.layout.order) for (auto &p : allPages()) if (p.id == id) add(p);
    for (auto &p : allPages()) add(p);
    return out;
}

static bool navButton(const PageInfo &p, ImVec2 size, bool withName) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool on = g.page == p.id;
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_Button, on ? rgba(g_theme.accent, .22f) : ImVec4{0, 0, 0, 0});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgba(g_theme.accent, on ? .28f : .12f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgba(g_theme.accent, .34f));
    const bool hit = ImGui::Button((std::string("##nav-") + p.id).c_str(), size);
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar();
    const float s = ImGui::GetFontSize() * 1.1f;
    const ImU32 c = col(on ? g_theme.accent : g_theme.muted);
    const float x = withName ? px(11) : (size.x - s) / 2;
    icon(p.icon, {at.x + x, at.y + (size.y - s) / 2}, s, c);
    if (withName) ImGui::GetWindowDrawList()->AddText({at.x + x + s + px(9), at.y + (size.y - ImGui::GetFontSize()) / 2}, col(on ? g_theme.text : g_theme.muted), p.name);
    else if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)) ImGui::SetTooltip("%s", p.name);
    return hit;
}
static void bar(const char *id, ImVec2 size, bool across, bool names) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(g_theme.sidebar, g_theme.panels));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(8), px(8)});
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(2), px(3)});
    ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened, across ? ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollbar : 0);
    float h = ImGui::GetFontSize() + px(18) * g_theme.spacing;
    // In a low window the rows move together before the bar scrolls.
    if (!across) {
        const float n = float(orderedPages(false).size()), head = names ? px(26) + (g_theme.fontSize + 7) * g_scale : 0;
        h = std::clamp((size.y - px(16) - head) / n - px(3), ImGui::GetFontSize() + px(4), h);
    }
    if (!across && names) {
        ImGui::SetCursorPos({px(18), px(14)});
        big("Olive", 7);
        ImGui::Dummy({0, px(4)});
    }
    bool first = true;
    for (auto *p : orderedPages(false)) {
        if (across && !first) ImGui::SameLine();
        first = false;
        const float w = across ? (names ? ImGui::CalcTextSize(p->name).x + ImGui::GetFontSize() * 1.1f + px(32) : h) : ImGui::GetContentRegionAvail().x;
        if (navButton(*p, {w, h}, names)) g.page = p->id;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

static void troublePage() {
    big("A file of yours is damaged");
    plain(g.trouble);
    muted("Olive does not write over it. Set aside, it stays beside its old place with a new name, and the game begins with a fresh one.");
    for (auto &f : g.troubleFiles) small(text(f));
    if (primary("Set it aside")) {
        try {
            for (auto &f : g.troubleFiles) { fs::path to = f; to += ".damaged-" + stamp(); replaceFile(f, to); }
            reload();
        } catch (const std::exception &e) { toast(e.what(), true); }
    }
    beside("Try again");
    if (button("Try again")) reload();
}

static void page(ImVec2 size) {
    const auto pages = orderedPages(false);
    const PageInfo *now = pages[0];
    for (auto *p : pages) if (g.page == p->id) now = p;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(size.x < px(640) ? 14 : 26), px(18)});
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
    ImGui::BeginChild((std::string("page-") + now->id).c_str(), size, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    ImGui::PopStyleVar(2);
    // Long lines are hard to read: the page does not get wider than this.
    const float room = ImGui::GetContentRegionAvail().x, most = px(1000);
    ImGui::BeginChild("in", {std::min(room, most), 0}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_NavFlattened);
    if (!g.trouble.empty()) troublePage();
    else {
        big(now->name, 10);
        muted(now->about);
        ImGui::Dummy({0, px(2)});
        // What goes wrong in a page is said, and closes neither Olive nor what is not saved.
        ImGuiErrorRecoveryState state;
        ImGui::ErrorRecoveryStoreState(&state);
        try {
            now->draw();
        } catch (const std::exception &e) {
            auto &io = ImGui::GetIO();
            bool *const say[] = {&io.ConfigErrorRecoveryEnableAssert, &io.ConfigErrorRecoveryEnableDebugLog, &io.ConfigErrorRecoveryEnableTooltip};
            bool had[3];
            for (int i = 0; i < 3; i++) had[i] = *say[i], *say[i] = false;
            ImGui::ErrorRecoveryTryToRecoverState(&state);
            for (int i = 0; i < 3; i++) *say[i] = had[i];
            toast(e.what(), true);
        }
    }
    ImGui::Dummy({0, px(10)});
    ImGui::EndChild();
    if (const char *to = std::getenv("OLIVE_SCROLL")) ImGui::SetScrollY(ImGui::GetScrollMaxY() * float(std::atof(to)));
    ImGui::EndChild();
}

static void bottom(ImVec2 at, ImVec2 size) {
    auto *d = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetWindowPos();
    d->AddRectFilled({o.x + at.x, o.y + at.y}, {o.x + at.x + size.x, o.y + at.y + size.y}, col(g_theme.sidebar, g_theme.panels));
    d->AddLine({o.x + at.x, o.y + at.y}, {o.x + at.x + size.x, o.y + at.y}, col(g_theme.border));
    const float y = at.y + (size.y - ImGui::GetFrameHeight()) / 2, pad = px(16), gap = ImGui::GetStyle().ItemSpacing.x;
    std::string missing;
    const bool can = ready(missing), changed = dirty();
    const std::string playText = g.running ? "Running" : can ? "Play" : missing;
    const float playWidth = std::max(px(110), buttonWidth(playText) + px(14)), saveWidth = buttonWidth("Save") + px(10), undoWidth = buttonWidth("Discard");
    const bool roomy = size.x > px(560);
    float x = at.x + size.x - pad - playWidth;
    ImGui::SetCursorPos({x, y});
    ImGui::BeginDisabled(g.running || installing() || !g.trouble.empty());
    if (primary(playText + "###play", {playWidth, 0})) {
        if (can) play();
        else if (missing == "Choose game") g.page = "play", searchGames();
        else g.page = "play", installAll();
    }
    ImGui::EndDisabled();
    x -= gap + saveWidth;
    ImGui::SetCursorPos({x, y});
    ImGui::BeginDisabled(!changed);
    if (ImGui::Button("Save", {saveWidth, 0}) && save()) toast(g.running ? "Saved. The running game takes most of it at its next start." : "Saved.");
    if (roomy) {
        x -= gap + undoWidth;
        ImGui::SetCursorPos({x, y});
        if (ImGui::Button("Discard")) discard();
    }
    ImGui::EndDisabled();

    const float left = at.x + pad, width = x - gap * 2 - left;
    for (auto &j : g_jobs) {
        if (!j->big) continue;
        std::string t;
        uint64_t done, all;
        { std::lock_guard<std::mutex> hold(j->progress->lock); t = j->progress->text, done = j->progress->done, all = j->progress->all; }
        const float stopWidth = buttonWidth("Stop");
        ImGui::SetCursorPos({left, y});
        ImGui::BeginDisabled(j->progress->stop);
        if (ImGui::Button("Stop")) j->progress->stop = true;
        ImGui::EndDisabled();
        const float bx = left + stopWidth + gap, bw = width - stopWidth - gap;
        if (all) t += "  " + sizeText(done) + " of " + sizeText(all);
        const std::string shown = shorten(t, bw);
        ImGui::SetCursorPos({bx, y - px(1)});
        ImGui::TextUnformatted(shown.c_str());
        ImGui::SetCursorPos({bx, y + ImGui::GetFontSize() + px(4)});
        ImGui::ProgressBar(all ? float(double(done) / double(all)) : -1.0f * float(ImGui::GetTime()), {bw, px(7)}, "");
        return;
    }
    const float r = px(4);
    const uint32_t c = changed ? g_theme.warning : g_theme.good;
    d->AddCircleFilled({o.x + left + r, o.y + at.y + size.y / 2}, r, col(c));
    ImGui::SetCursorPos({left + r * 2 + px(8), y + ImGui::GetStyle().FramePadding.y});
    ImGui::TextUnformatted(shorten(changed ? "Not saved yet" : "Everything is saved", width - r * 2 - px(8)).c_str());
}

static void questions() {
    if (g_asks.empty()) return;
    if (g_askNew) ImGui::OpenPopup("###ask"), g_askNew = false;
    const ImVec2 view = ImGui::GetMainViewport()->Size;
    const float w = std::min(px(540), view.x - px(40));
    ImGui::SetNextWindowSizeConstraints({w, 0}, {w, view.y - px(40)});
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5f, .5f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(22), px(18)});
    const bool open = ImGui::BeginPopupModal("###ask", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar);
    ImGui::PopStyleVar();
    if (!open) return;
    Ask &a = g_asks.front();
    big(a.title, 4);
    if (!a.text.empty()) plain(a.text);
    bool yes = false;
    if (!a.label.empty()) {
        muted(a.label);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        yes = input("##value", "", a.value, ImGuiInputTextFlags_EnterReturnsTrue);
    }
    if (a.body) a.body();
    ImGui::Dummy({0, px(4)});
    ImGui::BeginDisabled(!a.label.empty() && trim(a.value).empty());
    if (a.danger) ImGui::PushStyleColor(ImGuiCol_Text, rgba(g_theme.bad)), yes |= ImGui::Button(a.yes.c_str()), ImGui::PopStyleColor();
    else if (!a.yes.empty()) yes |= primary(a.yes);
    ImGui::EndDisabled();
    bool other = false;
    if (!a.other.empty()) beside(a.other), other = ImGui::Button(a.other.c_str());
    if (!a.yes.empty()) beside(a.no);
    const bool no = ImGui::Button(a.no.c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (yes || no || other) {
        const Ask done = std::move(a);
        g_asks.erase(g_asks.begin());
        ImGui::CloseCurrentPopup();
        g_askNew = !g_asks.empty();
        ImGui::EndPopup();
        try {
            if (yes && done.then) done.then(done.value);
            if (other && done.otherwise) done.otherwise();
        } catch (const std::exception &e) { toast(e.what(), true); }
        return;
    }
    ImGui::EndPopup();
}

// ---- for the platform ----
ImVec4 appBackground() { return rgba(g_theme.background | 255); }
bool appIsDark() { return contrast(g_theme.background | 255, 0xFFFFFFFF) > contrast(g_theme.background | 255, 0x000000FF); }

static std::string g_configProblem;
void appWindowSize(int &w, int &h) {
    g.paths = findPaths();
    try { g.config = loadConfig(g.paths); } catch (const std::exception &e) { g_configProblem = e.what(); }
    g.saved = g.config;
    w = g.config.width, h = g.config.height;
}
void appInit(float scale) {
    g_scale = std::clamp(scale, .75f, 4.f);
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigErrorRecoveryEnableAssert = false;
    g_theme = g.config.theme;
    applyTheme();
    if (!g_configProblem.empty()) {
        // Never written over: moved aside, and said.
        const fs::path file = g.paths.own / "config.json";
        fs::path to = file;
        to += ".damaged-" + stamp();
        try { replaceFile(file, to); } catch (const std::exception &) {}
        toast("Olive's own settings were damaged and are set aside as " + text(to.filename()) + ".", true);
    }
    findGame();
    reload();
    work("card", [](const Report &) -> Then { const Card c = findCard(); return [c] { g.card = c; }; });
    checkNeedsSoon();
    if (!g.config.note.empty()) toast(g.config.note, true);
    if (const std::string p = envText("OLIVE_PAGE"); !p.empty()) g.page = p;
}
void appBeforeFrame() {
    collect();
    if (!(g_theme == g.config.theme)) g_theme = g.config.theme, applyTheme();
}
void appFrame() {
    watch();
    auto *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar(3);
    backdrop();
    const ImVec2 v = ImGui::GetWindowSize(), o = ImGui::GetWindowPos();
    const float foot = ImGui::GetFrameHeight() + px(24), body = v.y - foot, more = std::max(0.f, g_theme.fontSize - 16);
    auto *d = ImGui::GetWindowDrawList();
    const std::string side = g.config.layout.side;
    if (side == "top") {
        float all = px(16);
        for (auto *p : orderedPages(false)) all += ImGui::CalcTextSize(p->name).x + ImGui::GetFontSize() * 1.1f + px(34);
        const float h = ImGui::GetFontSize() + px(18) * g_theme.spacing + px(16);
        ImGui::SetCursorPos({0, 0});
        bar("bar", {v.x, h}, true, all <= v.x);
        ImGui::SetCursorPos({0, h});
        page({v.x, body - h});
        d->AddLine({o.x, o.y + h}, {o.x + v.x, o.y + h}, col(g_theme.border));
    } else {
        const bool names = v.x >= px(820 + more * 20);
        const float w = names ? px(168 + more * 5) : ImGui::GetFontSize() + px(18) * g_theme.spacing + px(16);
        const float x = side == "right" ? v.x - w : 0;
        ImGui::SetCursorPos({x, 0});
        bar("bar", {w, body}, false, names);
        ImGui::SetCursorPos({side == "right" ? 0 : w, 0});
        page({v.x - w, body});
        const float line = o.x + (side == "right" ? x : w);
        d->AddLine({line, o.y}, {line, o.y + body}, col(g_theme.border));
    }
    bottom({0, body}, {v.x, foot});
    questions();
    ImGui::End();

    if (!g_toast.empty() && Clock::now() < g_toastUntil) {
        const float w = std::min(px(560), vp->Size.x * .8f);
        const ImVec2 ts = ImGui::CalcTextSize(g_toast.c_str(), nullptr, false, w), pad{px(18), px(12)};
        const ImVec2 a{vp->Pos.x + vp->Size.x - ts.x - pad.x * 2 - px(18), vp->Pos.y + vp->Size.y - foot - ts.y - pad.y * 2 - px(12)};
        const ImVec2 b{a.x + ts.x + pad.x * 2, a.y + ts.y + pad.y * 2};
        auto *f = ImGui::GetForegroundDrawList();
        f->AddRectFilled(a, b, col(g_theme.card | 255), px(g_theme.radius));
        f->AddRect(a, b, col(g_toastBad ? g_theme.bad : g_theme.good), px(g_theme.radius), 0, px(2));
        f->AddText(nullptr, 0, {a.x + pad.x, a.y + pad.y}, col(g_theme.text), g_toast.c_str(), nullptr, w);
        if (ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(a, b, false)) g_toast.clear();
    }
}
bool appBusy() { return !g_jobs.empty() || playing() || backdropBusy(); }
void appSetMinimized(bool m) { g.minimized = m; }
static bool mayClose(bool stop) {
    if (g_close) return true;
    if (!g_asks.empty()) return false;
    if (installing() && !stop) {
        ask({"An install is running", "Closing Olive stops it. What is downloaded is kept, and Install goes on from there.", "Stop and close", "Go on", [](const std::string &) { if (mayClose(true)) g_close = true; }, "", "", {}, false, {}, ""});
        return false;
    }
    if (!dirty()) return true;
    Ask a;
    a.title = "Save before closing?", a.text = "You changed something that is not saved yet.", a.yes = "Save and close", a.no = "Go back", a.other = "Close without saving";
    a.then = [](const std::string &) { g_close = save(); };
    a.otherwise = [] { g_close = true; };
    ask(a);
    return false;
}
bool appMayClose() { return mayClose(false); }
bool appWantsClose() { return g_close; }
void appShutdown() {
    for (auto &j : g_jobs) j->progress->stop = true;
    // Never leaves a file half moved: every job looks whether it was stopped. An open
    // dialog of the system does not, so Olive does not wait for it.
    for (auto &j : g_jobs) {
        if (j->name == "dialog") new std::future<Then>(std::move(j->result));
        else j->result.wait();
    }
    g_jobs.clear();
    const ImVec2 size = ImGui::GetMainViewport()->Size;
    if (!envText("OLIVE_SHOT").empty() || !envText("OLIVE_SCRIPT").empty()) { endSound(), freePictures(); return; }
    Config c = g.saved;
    c.width = int(std::lround(size.x / g_scale)), c.height = int(std::lround(size.y / g_scale));
    try { if (c.width >= 640 && c.height >= 420 && (c.width != g.saved.width || c.height != g.saved.height)) saveConfig(g.paths, c); } catch (const std::exception &) {}
    endSound();
    freePictures();
}
