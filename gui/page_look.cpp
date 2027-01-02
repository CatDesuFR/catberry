#include "state.h"

#include "../src/sha256.h"

#include <algorithm>
#include <cmath>

// ---- skies ----
static Texture g_view, g_sample, g_pointer;
static std::map<std::string, Texture> g_thumbs;
static float g_yaw = 0, g_pitch = 0.12f;
static std::shared_ptr<Cube> g_new;     // imported, not added yet
static std::shared_ptr<Cube> g_newSmall;
static std::string g_newName;
static std::string g_pointerShown = "-";

void freePages() {
    for (auto *t : {&g_view, &g_sample, &g_pointer}) t->clear();
    for (auto &t : g_thumbs) t.second.clear();
    g_thumbs.clear();
}

// A view that turns while the mouse is held on it.
static void lookAround(const char *id, Texture &tex, float h, bool anew, const std::function<Picture(int, int)> &draw) {
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, {w, h}, ImGuiButtonFlags_EnableNav);
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 0)) {
        const ImVec2 m = ImGui::GetIO().MouseDelta;
        g_yaw -= m.x / w * 1.6f, g_pitch = std::clamp(g_pitch + m.y / h * 1.0f, -1.5f, 1.5f);
        anew |= m.x != 0 || m.y != 0;
    }
    if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)
        for (auto [key, x, y] : {std::tuple<ImGuiKey, float, float>{ImGuiKey_J, -.05f, 0}, {ImGuiKey_L, .05f, 0}, {ImGuiKey_I, 0, .05f}, {ImGuiKey_K, 0, -.05f}})
            if (ImGui::IsKeyPressed(key)) g_yaw += x, g_pitch = std::clamp(g_pitch + y, -1.5f, 1.5f), anew = true;
    const float s = std::min(1.f, 900 / w);
    const int pw = std::max(16, int(w * s)), ph = std::max(16, int(h * s));
    if (anew || !tex.id || tex.w != pw || tex.h != ph) tex.set(draw(pw, ph));
    if (tex.id) ImGui::GetWindowDrawList()->AddImageRounded(tex.id, at, {at.x + w, at.y + h}, {0, 0}, {1, 1}, IM_COL32_WHITE, px(g_theme.radius));
}

static std::string skyName(const std::string &id) {
    if (id.empty()) return "The game's own";
    for (auto &d : drawnSkies()) if ("olive." + std::string(d.id) == id) return d.name;
    const Mod *m = g.packs.find(id);
    return m ? m->name : id;
}

static void chooseSky(const std::string &id) {
    const Mod *there = g.packs.find(id);
    if (id.empty() || there) return g.state->setSky(id);
    for (auto &d : drawnSkies()) {
        if ("olive." + std::string(d.id) != id) continue;
        work("sky-make", [id, name = std::string(d.name), draw = std::string(d.id), packs = g.paths.packs()](const Report &) -> Then {
            createPack(packs, {{"format", 1}, {"id", id}, {"name", name}, {"version", "1.0.0"}, {"sky", "sky"}}, drawSky(draw, 1024).files());
            return [id] { rescan(), g.state->setSky(id); };
        });
    }
}

static void importFiles(Pick what) {
    pick(what, what == Pick::Folder ? "Choose a folder with six pictures" : "Choose a panorama, six pictures or a zip", "Pictures", {"png", "jpg", "jpeg", "tga", "bmp", "hdr", "zip", "tex"}, [what](const std::vector<fs::path> &chosen) {
        work("sky-read", [what, chosen](const Report &) -> Then {
            std::vector<fs::path> files = chosen;
            if (what == Pick::Folder) {
                files.clear();
                for (auto &f : filesIn(chosen[0])) if (f.find('/') == std::string::npos && faceOf(f) >= 0) files.push_back(chosen[0] / path8(f));
                if (files.size() != 6) throw Fail("That folder does not hold six pictures named like front, back, left, right, up and down.");
            }
            auto cube = std::make_shared<Cube>(importSky(files));
            auto little = std::make_shared<Cube>(cube->small(384));
            const std::string name = files.size() == 1 ? text(files[0].stem()) : text(files[0].parent_path().filename());
            return [=] { g_new = cube, g_newSmall = little, g_newName = name.substr(0, 60), g_view.clear(); };
        });
    });
}

static void newSky() {
    beginCard("new");
    big("New sky", 2);
    muted("Look around in it. When something does not fit together, put it right before you add it.");
    static Cube last;
    lookAround("##newview", g_view, px(260), false, [](int w, int h) { return g_newSmall->view(w, h, g_yaw, g_pitch, 1.3f, 1, {255, 255, 255}); });
    auto turn = [](int face) { g_new->turn(face, 1), g_newSmall->turn(face, 1), g_view.clear(); };
    if (button("Turn the top")) turn(Cube::Up);
    beside("Turn the bottom");
    if (button("Turn the bottom")) turn(Cube::Down);
    beside("Swap left and right");
    if (button("Swap left and right")) {
        for (auto &c : {g_new, g_newSmall}) std::swap(c->faces[Cube::Left], c->faces[Cube::Right]);
        g_view.clear();
    }
    ImGui::SetNextItemWidth(std::min(px(280), ImGui::GetContentRegionAvail().x));
    input("##name", "Name", g_newName);
    const bool named = !slug(g_newName).empty() && !trim(g_newName).empty();
    beside("Add and use it");
    ImGui::BeginDisabled(!named || working("sky-make"));
    if (primary("Add and use it")) {
        const std::string id = ownPackId(g_newName), name = trim(g_newName);
        work("sky-make", [cube = g_new, id, name, packs = g.paths.packs()](const Report &) -> Then {
            createPack(packs, {{"format", 1}, {"id", id}, {"name", name}, {"version", "1.0.0"}, {"sky", "sky"}}, cube->files());
            return [=] { rescan(), g.state->setSky(id), g_new.reset(), g_newSmall.reset(), g_view.clear(), toast(name + " is added. Save to keep it in use."); };
        });
    }
    ImGui::EndDisabled();
    beside("Cancel");
    if (button("Cancel")) g_new.reset(), g_newSmall.reset(), g_view.clear();
    endCard();
}

static void tile(const std::string &id, const std::string &name, float w) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float h = w * .56f, all = h + ImGui::GetFontSize() + px(16);
    const bool on = g.state->sky() == id;
    ImGui::PushID(("sky" + id).c_str());
    if (ImGui::InvisibleButton("##tile", {w, all}, ImGuiButtonFlags_EnableNav)) chooseSky(id);
    const bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
    auto *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + w, at.y + all}, col(g_theme.card, g_theme.panels), px(g_theme.radius));
    if (!id.empty()) {
        auto &t = g_thumbs[id];
        if (!t.id && ImGui::IsItemVisible()) if (const Cube *c = skyCube(id)) t.set(c->view(240, 134, 0, .15f, 1.5f, 1, {255, 255, 255}));
        if (t.id) d->AddImageRounded(t.id, at, {at.x + w, at.y + h}, {0, 0}, {1, 1}, IM_COL32_WHITE, px(g_theme.radius), ImDrawFlags_RoundCornersTop);
    } else {
        const float s = h * .4f;
        icon(Icon::Play, {at.x + (w - s) / 2, at.y + (h - s) / 2}, s, col(g_theme.muted));
    }
    d->AddText({at.x + px(10), at.y + h + px(7)}, col(g_theme.text), shorten(name, w - px(20)).c_str());
    d->AddRect(at, {at.x + w, at.y + all}, col(on ? g_theme.accent : hot ? g_theme.muted : g_theme.border), px(g_theme.radius), 0, on ? px(3) : px(1));
    ImGui::PopID();
}

void pageSkies() {
    if (g_new) return newSky();
    Look look = g.state->look();
    const std::string now = g.state->sky();
    beginCard("now");
    big(skyName(now), 2);
    if (now.empty()) muted("The sky stays as the game draws it.");
    else if (const Cube *c = skyCube(now)) {
        static std::string shown;
        static Look with;
        const bool anew = shown != now || !(with == look);
        shown = now, with = look;
        lookAround("##view", g_view, px(240), anew, [&](int w, int h) { return c->view(w, h, g_yaw + look.turn * 3.14159265f / 180, g_pitch, 1.3f, look.skyBrightness, look.skyTint); });
        small("Hold the mouse on it to look around.");
        ImGui::SetNextItemWidth(std::min(px(360), ImGui::GetContentRegionAvail().x * .7f));
        bool changed = slider("Turned by", &look.turn, 0, 360, "%.0f degrees");
        ImGui::SetNextItemWidth(std::min(px(360), ImGui::GetContentRegionAvail().x * .7f));
        changed |= slider("Brightness", &look.skyBrightness, 0.05f, 4, "%.2f");
        ImGui::SetNextItemWidth(std::min(px(360), ImGui::GetContentRegionAvail().x * .7f));
        changed |= colourEdit("Tint", look.skyTint);
        if (button("As it was")) look.turn = 0, look.skyBrightness = 1, look.skyTint = {255, 255, 255}, changed = true;
        if (changed) g.state->setLook(look);
        const Mod *m = g.packs.find(now);
        if (m && (startsWith(now, "my.") || startsWith(now, "shared."))) {
            beside("Delete this sky");
            if (button("Delete this sky", !g.running)) {
                Ask a;
                a.title = "Delete " + m->name + "?", a.text = "Its pictures are deleted from Olive. The files you made it from stay.", a.yes = "Delete", a.danger = true;
                a.then = [now](const std::string &) {
                    removePack(g.paths.packs(), now);
                    g.state->setSky(""), g.state->forget(now), rescan();
                    forgetSky(now), g_thumbs[now].clear(), g_view.clear();
                };
                ask(a);
            }
        }
    } else muted("Reading its pictures...");
    endCard();
    if (primary("Add your own")) importFiles(Pick::Files);
    beside("From a folder with six");
    if (button("From a folder with six")) importFiles(Pick::Folder);
    if (working("sky-read") || working("sky-make")) ImGui::SameLine(), muted("Working on it...");
    small("One panorama (2:1), a 4 x 3 cross, six pictures, or a zip with six, also one made for Roblox.");

    std::vector<std::pair<std::string, std::string>> all = {{"", "The game's own"}};
    for (auto &m : g.packs.mods) if (!m.sky.empty() && !startsWith(m.id, "olive.")) all.push_back({m.id, m.name});
    for (auto &d : drawnSkies()) all.push_back({"olive." + std::string(d.id), d.name});
    const float room = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
    const int across = std::max(2, int(room / px(190)));
    const float w = std::floor((room - gap * float(across - 1)) / float(across));
    for (size_t i = 0; i < all.size(); i++) {
        if (i % size_t(across)) ImGui::SameLine();
        tile(all[i].first, all[i].second, w);
    }
}

// ---- how the game looks ----
static void grade(Picture &p, const Look &l) {  // as the engine does it, in linear light
    static float from[256];
    if (from[255] == 0) for (int i = 0; i < 256; i++) from[i] = std::pow(float(i) / 255, 2.2f);
    const float t[3] = {from[l.tint[0]] * l.brightness, from[l.tint[1]] * l.brightness, from[l.tint[2]] * l.brightness};
    for (size_t i = 0; i < p.px.size(); i += 4) {
        float c[3] = {from[p.px[i]], from[p.px[i + 1]], from[p.px[i + 2]]};
        float light = .2126f * c[0] + .7152f * c[1] + .0722f * c[2];
        if (light > 1e-6f) { const float k = std::pow(light / .18f, l.contrast - 1); for (float &v : c) v *= k; light *= k; }
        for (int n = 0; n < 3; n++) p.px[i + size_t(n)] = (unsigned char)(255 * std::pow(std::clamp(std::max(0.f, light + (c[n] - light) * l.saturation) * t[n], 0.f, 1.f), 1 / 2.2f));
    }
}

void pageInGame() {
    Look look = g.state->look();
    const Look was = look;
    section("Picture", "Over the game's world, not its menus. Works while an upscaler is on, and every preset in Graphics turns one on.");
    beginCard("picture");
    const std::string sky = g.state->sky().empty() || !g.packs.find(g.state->sky()) ? "olive.golden-hour" : g.state->sky();
    if (const Cube *c = skyCube(sky)) {
        static Look with;
        static std::string shown;
        const bool anew = !(with == look) || shown != sky;
        with = look, shown = sky;
        lookAround("##sample", g_sample, px(190), anew, [&](int w, int h) { Picture p = c->view(w, h, g_yaw, g_pitch, 1.3f, 1, {255, 255, 255}); grade(p, look); return p; });
    } else muted("Drawing an example...");
    const float w = std::min(px(360), ImGui::GetContentRegionAvail().x * .7f);
    ImGui::SetNextItemWidth(w), slider("Brightness", &look.brightness, .3f, 2, "%.2f");
    ImGui::SetNextItemWidth(w), slider("Contrast", &look.contrast, .5f, 1.6f, "%.2f");
    ImGui::SetNextItemWidth(w), slider("Colour", &look.saturation, 0, 2, "%.2f");
    ImGui::SetNextItemWidth(w), colourEdit("Tint", look.tint);
    bool first = true;
    struct Ready { const char *name; float b, c, s; Rgb t; };
    for (const Ready &r : {Ready{"As the game has it", 1, 1, 1, {255, 255, 255}}, {"Warm film", 1.02f, 1.1f, .95f, {255, 241, 222}}, {"Cold night", .95f, 1.12f, .85f, {218, 232, 255}},
                           {"Vivid", 1.03f, 1.08f, 1.35f, {255, 255, 255}}, {"Black and white", 1, 1.15f, 0, {255, 255, 255}}}) {
        if (!first) beside(r.name);
        first = false;
        if (button(r.name)) look.brightness = r.b, look.contrast = r.c, look.saturation = r.s, look.tint = r.t;
    }
    endCard();

    section("Pointer", "In the game's menus.");
    beginCard("pointer");
    const fs::path file = look.pointer.empty() ? fs::path() : g.paths.mods() / path8(look.pointer);
    if (g_pointerShown != look.pointer) {
        g_pointerShown = look.pointer, g_pointer.clear();
        if (!look.pointer.empty()) try { g_pointer.set(readPicture(file)); } catch (const std::exception &e) { toast(e.what(), true); }
    }
    if (g_pointer.id) {
        // Click on the picture to say where it points.
        const float s = std::max(1.f, std::floor(px(128) / float(std::max(g_pointer.w, g_pointer.h))));
        const ImVec2 at = ImGui::GetCursorScreenPos(), size{float(g_pointer.w) * s, float(g_pointer.h) * s};
        if (ImGui::InvisibleButton("##hot", size)) {
            const ImVec2 m = ImGui::GetIO().MousePos;
            look.pointerAt = {std::clamp(int((m.x - at.x) / s), 0, g_pointer.w - 1), std::clamp(int((m.y - at.y) / s), 0, g_pointer.h - 1)};
        }
        auto *d = ImGui::GetWindowDrawList();
        d->AddRectFilled(at, {at.x + size.x, at.y + size.y}, IM_COL32(128, 128, 128, 255));
        d->AddImage(g_pointer.id, at, {at.x + size.x, at.y + size.y});
        const ImVec2 h{at.x + (float(look.pointerAt[0]) + .5f) * s, at.y + (float(look.pointerAt[1]) + .5f) * s};
        d->AddCircle(h, px(7), IM_COL32(0, 0, 0, 255), 0, px(4)), d->AddCircle(h, px(7), IM_COL32(255, 80, 80, 255), 0, px(2));
        small("The ring is the spot that points. Press on the picture to move it.");
    } else muted("The game's own pointer.");
    if (button("Choose a picture"))
        pick(Pick::File, "Choose a small PNG", "Pictures", {"png"}, [](const std::vector<fs::path> &f) {
            try {
                // Made anew, and not larger than a pointer can be.
                const std::string data = png(smaller(readPicture(f[0]), 128));
                const std::string name = "pointer-" + sha256Hex(data).substr(0, 12) + ".png";
                writeWhole(g.paths.mods() / name, data);
                Look l = g.state->look();
                l.pointer = name, l.pointerAt = {0, 0};
                g.state->setLook(l);
            } catch (const std::exception &e) { toast(e.what(), true); }
        });
    if (!look.pointer.empty()) {
        beside("The game's own");
        if (button("The game's own")) look.pointer.clear(), look.pointerAt = {0, 0};
    }
    endCard();

    section("F10 menu");
    beginCard("menu");
    for (auto &[key, name, usual] : {std::tuple<const char *, const char *, Rgb>{"accent", "Chosen row", {169, 194, 93}}, {"background", "Background", {18, 21, 15}}, {"text", "Text", {241, 244, 234}}}) {
        ImGui::PushID(key);
        bool own = look.menu.count(key) > 0;
        if (tick(name, &own)) { if (own) look.menu[key] = usual; else look.menu.erase(key); }
        if (own) ImGui::SetNextItemWidth(px(220)), colourEdit("##colour", look.menu[key]);
        ImGui::PopID();
    }
    if (look.menu.count("text") && look.menu.count("background")) {
        auto u = [](const Rgb &c) { return uint32_t(c[0]) << 24 | uint32_t(c[1]) << 16 | uint32_t(c[2]) << 8 | 255u; };
        if (contrast(u(look.menu["text"]), u(look.menu["background"])) < 4.5f) coloured(g_theme.warning, "This text will be hard to read on this background.");
    }
    if (button("Like Olive now")) {
        auto c = [](uint32_t v) { return Rgb{int(v >> 24), int(v >> 16 & 255), int(v >> 8 & 255)}; };
        look.menu = {{"accent", c(g_theme.accent)}, {"background", c(g_theme.background)}, {"text", c(g_theme.text)}};
    }
    small("What is not ticked stays as the engine has it.");
    endCard();
    if (const Option *o = settingsList().find("text")) optionRow(*o);

    section("Intro");
    bool on;
    if (switchRow("intro", "Skip the intro films", "", g.config.start.skipIntro, on)) g.config.start.skipIntro = on;
    muted("The speedometer, map, phone and loading pictures are inside the game's closed files. Olive does not open those, so they stay as they are.");
    if (!(look == was)) g.state->setLook(look);
}

// ---- how Olive looks ----
struct Looks { Theme theme; Layout layout; };
static std::vector<Looks> g_undo;
static Looks g_last;
static bool g_known = false;

static void themeTile(const std::string &title, const Theme &t, float w, bool on, const std::function<void()> &use) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float h = px(66), all = h + ImGui::GetFontSize() + px(16), r = px(std::min(g_theme.radius, 14.f));
    if (ImGui::InvisibleButton(("##theme" + title).c_str(), {w, all}, ImGuiButtonFlags_EnableNav)) use();
    const bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
    auto *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + w, at.y + all}, col(g_theme.card, g_theme.panels), r);
    d->AddRectFilled(at, {at.x + w, at.y + h}, col(t.background | 255), r, ImDrawFlags_RoundCornersTop);
    d->AddRectFilled(at, {at.x + w * .24f, at.y + h}, col(t.sidebar | 255), r, ImDrawFlags_RoundCornersTopLeft);
    const float cr = px(std::min(t.radius, 12.f)) * .6f;
    d->AddRectFilled({at.x + w * .31f, at.y + h * .18f}, {at.x + w * .92f, at.y + h * .84f}, col(t.card | 255), cr);
    d->AddRect({at.x + w * .31f, at.y + h * .18f}, {at.x + w * .92f, at.y + h * .84f}, col(t.border), cr);
    d->AddRectFilled({at.x + w * .38f, at.y + h * .32f}, {at.x + w * .72f, at.y + h * .4f}, col(t.text), 2);
    d->AddRectFilled({at.x + w * .38f, at.y + h * .47f}, {at.x + w * .62f, at.y + h * .53f}, col(t.muted), 2);
    d->AddRectFilled({at.x + w * .70f, at.y + h * .6f}, {at.x + w * .87f, at.y + h * .75f}, col(t.accent), cr);
    d->AddText({at.x + px(10), at.y + h + px(7)}, col(g_theme.text), shorten(title, w - px(20)).c_str());
    d->AddRect(at, {at.x + w, at.y + all}, col(on ? g_theme.accent : hot ? g_theme.muted : g_theme.border), r, 0, on ? px(3) : px(1));
}

static void pagesCard() {
    Layout &l = g.config.layout;
    beginCard("pages");
    const auto pages = orderedPages(true);
    std::vector<std::string> order;
    for (auto *p : pages) order.push_back(p->id);
    int up = -1;
    for (size_t i = 0; i < pages.size(); i++) {
        ImGui::PushID(pages[i]->id);
        if (button("Up", i > 0)) up = int(i);
        ImGui::SameLine();
        if (button("Down", i + 1 < pages.size())) up = int(i) + 1;
        ImGui::SameLine();
        const std::string id = pages[i]->id;
        const bool always = id == "play" || id == "look";
        bool shown = always || std::find(l.hidden.begin(), l.hidden.end(), id) == l.hidden.end();
        ImGui::BeginDisabled(always);
        if (tick(pages[i]->name, &shown)) {
            l.hidden.erase(std::remove(l.hidden.begin(), l.hidden.end(), id), l.hidden.end());
            if (!shown) l.hidden.push_back(id);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    if (up > 0) std::swap(order[size_t(up)], order[size_t(up) - 1]), l.order = order;
    if (button("Usual order, all shown")) l.order.clear(), l.hidden.clear();
    endCard();
}

void pageLook() {
    Theme &t = g.config.theme;
    Layout &l = g.config.layout;
    const Looks begin{t, l};
    if (!g_known) g_last = begin, g_known = true;

    if (button("Undo", !g_undo.empty())) t = g_undo.back().theme, l = g_undo.back().layout, g_last = g_undo.back(), g_undo.pop_back();
    beside("Save as a theme");
    if (button("Save as a theme")) {
        Ask a;
        a.title = "Save as a theme", a.label = "Its name", a.yes = "Save";
        a.then = [](const std::string &name) { saveTheme(g.paths.own / "themes", g.config.theme, name), toast(trim(name) + " is saved."); };
        ask(a);
    }
    beside("Load a CSS file");
    if (button("Load a CSS file"))
        pick(Pick::File, "Choose a theme", "Themes", {"css"}, [](const std::vector<fs::path> &f) {
            try {
                std::string css;
                if (!readFile(f[0], css, 1 << 20)) throw Fail("That file cannot be read.");
                g.config.theme = readTheme(css, f[0].parent_path());
                toast(text(f[0].stem()) + " is in use. Save to keep it.");
            } catch (const std::exception &e) { toast(e.what(), true); }
        });

    section("Themes");
    static std::vector<OwnTheme> own;
    static Clock::time_point next;
    if (Clock::now() > next) own = ownThemes(g.paths.own / "themes"), next = Clock::now() + std::chrono::seconds(2);
    const float room = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
    const int across = std::max(2, int(room / px(170)));
    const float w = std::floor((room - gap * float(across - 1)) / float(across));
    int n = 0;
    std::string chosenOwn;
    fs::path chosenFile;
    static std::map<std::string, std::pair<std::string, Theme>> read;  // by file: its text, and what it says
    auto add = [&](const std::string &title, const Theme &x) {
        if (n++ % across) ImGui::SameLine();
        const bool on = x == t;
        themeTile(title, x, w, on, [&] { t = x; });
        return on;
    };
    for (auto &b : builtinThemes()) add(b.title, readTheme(b.css, {}));
    for (auto &o : own) {
        const std::string css = readOrEmpty(o.file, 1 << 20);
        auto &r = read[text(o.file)];
        if (r.first != css) { r.first = css; try { r.second = readTheme(css, o.file.parent_path()); } catch (const std::exception &) { continue; } }
        if (add(o.title, r.second)) chosenOwn = o.title, chosenFile = o.file;
    }
    if (!chosenOwn.empty() && button("Delete " + chosenOwn)) {
        Ask a;
        a.title = "Delete the theme " + chosenOwn + "?", a.text = "Olive keeps looking like this until you choose another.", a.yes = "Delete", a.danger = true;
        a.then = [chosenFile](const std::string &) { std::error_code ec; fs::remove(chosenFile, ec); next = {}; };
        ask(a);
    }

    section("Colours");
    beginCard("colours");
    const int columns = room > px(560) ? 2 : 1;
    if (ImGui::BeginTable("colours", columns)) {
        for (auto &c : themeColours()) {
            ImGui::TableNextColumn();
            ImGui::PushID(c.name);
            ImGui::SetNextItemWidth(px(170));
            colourEdit(c.label, t.*c.value);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (contrast(t.text, t.background | 255) < 4.5f || contrast(t.text, t.card | 255) < 4.5f) coloured(0xD02020FF, "The text is hard to read on these colours.");
    else if (contrast(t.accentText, t.accent | 255) < 4.5f) coloured(g_theme.warning, "The text on the main buttons is hard to read.");
    endCard();

    section("Text and shape");
    beginCard("shape");
    const float sw = std::min(px(300), ImGui::GetContentRegionAvail().x * .6f);
    // Taken over when the slider is let go: a page that grows under the mouse cannot be used.
    static float size = 0, space = 0;
    static bool held = false;
    if (!held) size = t.fontSize, space = t.spacing;
    ImGui::SetNextItemWidth(sw), slider("Text size", &size, 12, 28, "%.0f");
    bool now = ImGui::IsItemActive();
    ImGui::SetNextItemWidth(sw), slider("Compact to roomy", &space, .7f, 1.4f, "%.2f");
    now |= ImGui::IsItemActive();
    if (held && !now) t.fontSize = std::round(size), t.spacing = std::round(space * 100) / 100;
    held = now;
    ImGui::SetNextItemWidth(sw), slider("Round corners", &t.radius, 0, 24, "%.0f");
    ImGui::SetNextItemWidth(sw), slider("Solid panels", &t.panels, .3f, 1, "%.2f");
    plain("Font: " + (t.font.empty() ? "Olive's own" : text(path8(t.font).stem())));
    if (button("Choose a font"))
        pick(Pick::File, "Choose a font", "Fonts", {"ttf", "otf"}, [](const std::vector<fs::path> &f) {
            std::string data;
            if (!readFile(f[0], data, 64 << 20) || !fontUsable(data)) return toast("That font cannot be used.", true);
            g.config.theme.font = text(f[0]);
        });
    if (!t.font.empty()) { beside("Olive's own font"); if (button("Olive's own font")) t.font.clear(); }
    endCard();

    section("Picture behind everything");
    beginCard("behind");
    plain(t.picture.empty() ? "None" : text(path8(t.picture).filename()));
    if (button("Choose a picture"))
        pick(Pick::File, "Choose a picture", "Pictures", {"png", "jpg", "jpeg", "bmp", "tga"}, [](const std::vector<fs::path> &f) {
            g.config.theme.picture = text(f[0]);
            if (g.config.theme.panels > .9f) g.config.theme.panels = .8f;
        });
    if (!t.picture.empty()) {
        beside("No picture");
        if (button("No picture")) t.picture.clear();
        ImGui::SetNextItemWidth(sw), slider("Strength", &t.pictureStrength, 0, 1, "%.2f");
        ImGui::SetNextItemWidth(sw), slider("Blur", &t.pictureBlur, 0, 40, "%.0f");
    }
    endCard();

    section("Bar with the pages");
    beginRow("side", "Where it is", "", px(160));
    if (ImGui::BeginCombo("##side", l.side == "left" ? "Left" : l.side == "right" ? "Right" : "Top")) {
        for (auto [id, name] : {std::pair<const char *, const char *>{"left", "Left"}, {"right", "Right"}, {"top", "Top"}}) if (ImGui::Selectable(name, l.side == id)) l.side = id;
        ImGui::EndCombo();
    }
    endRow();
    pagesCard();

    // One step of undo for each change that came to rest.
    const Looks end{t, l};
    if (!(end.theme == g_last.theme && end.layout == g_last.layout) && !ImGui::IsAnyItemActive()) {
        g_undo.push_back(g_last);
        if (g_undo.size() > 100) g_undo.erase(g_undo.begin());
        g_last = end;
    }
}
