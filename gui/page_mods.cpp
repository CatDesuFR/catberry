#include "state.h"

#include <algorithm>

// Packs Olive makes for a sky or sounds have pages of their own.
static bool ownPack(const Mod &m) { return (startsWith(m.id, "my.") || startsWith(m.id, "shared.") || startsWith(m.id, "olive.")) && m.code.empty() && m.files.empty(); }

static void installFiles(const std::vector<fs::path> &files) {
    for (auto &f : files) {
        uint64_t bytes = 0;
        Mod m;
        try { m = inspectPack(f, &bytes); } catch (const std::exception &e) { toast(text(f.filename()) + ": " + e.what(), true); continue; }
        Ask a;
        const Mod *old = g.packs.find(m.id);
        a.title = (old ? "Update " : "Install ") + m.name + "?";
        a.text = "Version " + m.version + (old ? ", now " + old->version : "") + (m.author.empty() ? "" : ", by " + m.author) + ", " + sizeText(bytes) + "." + (m.description.empty() ? "" : "\n\n" + m.description);
        if (!m.code.empty())
            a.body = [] { coloured(g_theme.warning, "This mod contains a program. It can do everything you can do on this PC. Install it only when you trust who made it."); };
        a.yes = old ? "Update" : "Install";
        a.then = [f](const std::string &) {
            work("pack", [f, p = g.paths.packs()](const Report &) -> Then {
                const Mod got = installPack(f, p);
                return [got] { g.state->added(got.id), rescan(), toast(got.name + " is installed. Switch it on, then save."); };
            });
        };
        ask(a);
    }
}

static void settingsOf(const Mod &m) {
    for (auto &s : m.settings) {
        Json v = g.state->value(m, s);
        ImGui::PushID(s.key.c_str());
        if (s.type == "bool") {
            bool on = v.get<bool>();
            if (tick(s.name, &on)) g.state->setValue(m, s, on);
        } else {
            plain(s.name);
            ImGui::SetNextItemWidth(std::min(px(280), ImGui::GetContentRegionAvail().x));
            if (s.type == "int") {
                int n = v.get<int>();
                if (ImGui::InputInt("##v", &n)) {
                    if (!s.min.is_null()) n = std::max(n, int(s.min.get<double>()));
                    if (!s.max.is_null()) n = std::min(n, int(s.max.get<double>()));
                    g.state->setValue(m, s, n);
                }
            } else if (s.type == "float") {
                float n = v.get<float>();
                const bool both = !s.min.is_null() && !s.max.is_null();
                if (both ? slider("##v", &n, s.min.get<float>(), s.max.get<float>(), "%.2f") : ImGui::InputFloat("##v", &n, 0.1f)) if (s.accepts(Json(n))) g.state->setValue(m, s, n);
            } else if (s.type == "choice") {
                if (ImGui::BeginCombo("##v", v.get<std::string>().c_str())) {
                    for (auto &c : s.choices) if (ImGui::Selectable(c.c_str(), v == c)) g.state->setValue(m, s, c);
                    ImGui::EndCombo();
                }
            } else {
                std::string t = v.get<std::string>();
                if (input("##v", "", t)) g.state->setValue(m, s, t);
            }
        }
        if (!s.about.empty()) small(s.about);
        ImGui::PopID();
    }
}

static void loadNow(const Mod &m) {
    work("inject", [code = m.dir / path8(m.code), dir = g.paths.mods() / "inject", name = m.name](const Report &r) -> Then {
        const std::string id = "olive-" + stamp();
        std::string data;
        if (!readFile(code, data)) throw Fail("The mod's library could not be read.");
        writeWhole(dir / (id + ".dll"), data);
        writeWhole(dir / (id + ".load"), "");
        std::string said;
        for (int i = 0; i < 80 && said.empty() && !r.stopped(); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            said = trim(readOrEmpty(dir / (id + ".done"), 1 << 16));
        }
        std::error_code ec;
        fs::remove(dir / (id + ".done"), ec);
        if (said.empty()) fs::remove(dir / (id + ".load"), ec);
        if (said != "ok") throw Fail(name + " was not loaded: " + (said.empty() ? "the game did not answer." : said));
        return [name] { toast(name + " is loaded into the running game."); };
    });
}

void pageMods() {
    if (primary("Install a mod")) pick(Pick::Files, "Choose mods", "Mods", {"larpmod", "zip"}, installFiles);
    beside("Open the mods folder");
    if (button("Open the mods folder")) {
        std::error_code ec;
        fs::create_directories(g.paths.packs(), ec);
        openOutside(g.paths.packs());
    }
    beside("Look again");
    if (button("Look again")) rescan();

    g.resolved = resolve(g.packs.mods, *g.state);
    std::vector<const Mod *> list;
    for (auto &id : g.state->order()) if (const Mod *m = g.packs.find(id); m && !ownPack(*m) && std::find(list.begin(), list.end(), m) == list.end()) list.push_back(m);
    for (auto &m : g.packs.mods) if (!ownPack(m) && std::find(list.begin(), list.end(), &m) == list.end()) list.push_back(&m);
    if (list.empty()) {
        beginCard("none");
        plain("No mods yet.");
        muted("A mod is a .larpmod file. The engine's sdk folder explains how to make one.");
        endCard();
    }
    std::vector<std::string> order;
    for (auto *m : list) order.push_back(m->id);
    int up = -1;
    for (size_t i = 0; i < list.size(); i++) {
        const Mod &m = *list[i];
        ImGui::PushID(m.id.c_str());
        bool on = g.state->on(m.id);
        beginRow("mod", m.name + "  " + m.version, (m.author.empty() ? "" : "By " + m.author + ". ") + m.description, px(46));
        if (toggle("##on", &on)) g.state->turn(m.id, on);
        if (auto p = g.resolved.problems.find(m.id); p != g.resolved.problems.end() && on) coloured(g_theme.bad, "Left out: " + p->second);
        if (button("Up", i > 0)) up = int(i);
        beside("Down");
        if (button("Down", i + 1 < list.size())) up = int(i) + 1;
        if (!m.code.empty() && g.mayLoad && g.running) {
            beside("Load it now");
            if (button("Load it now", !working("inject"))) loadNow(m);
        }
        beside("Remove");
        if (button("Remove", !g.running)) {
            Ask a;
            a.title = "Remove " + m.name + "?", a.text = "Its files are deleted. To have it again you need its .larpmod file.", a.yes = "Remove", a.danger = true;
            a.then = [id = m.id](const std::string &) {
                removePack(g.paths.packs(), id);
                g.state->forget(id), rescan();
            };
            ask(a);
        }
        if (!m.settings.empty() && ImGui::TreeNode("Settings")) settingsOf(m), ImGui::TreePop();
        endRow();
        ImGui::PopID();
    }
    if (up > 0) {
        std::swap(order[size_t(up)], order[size_t(up) - 1]);
        // Packs without a row here keep their place at the front.
        std::vector<std::string> whole;
        for (auto &id : g.state->order()) if (std::find(order.begin(), order.end(), id) == order.end()) whole.push_back(id);
        whole.insert(whole.end(), order.begin(), order.end());
        g.state->setOrder(whole);
    }
    // Walks through all files of the mods, so only when something is another.
    static std::vector<std::pair<std::string, std::vector<std::string>>> both;
    static std::pair<int, std::vector<std::string>> of{-1, {}};
    if (const std::pair<int, std::vector<std::string>> now{g.packsRead, g.resolved.order}; now != of) both = conflicts(g.packs.mods, now.second), of = now;
    if (!both.empty()) {
        section("Changed by more than one", "The last one is used.");
        beginCard("conflicts");
        size_t n = 0;
        for (auto &[what, who] : both) {
            if (++n > 40) { muted(std::to_string(both.size() - 40) + " more."); break; }
            std::string names;
            for (auto &id : who) if (const Mod *m = g.packs.find(id)) names += (names.empty() ? "" : ", then ") + m->name;
            plain(what + ": " + names);
        }
        endCard();
    }
    if (!g.packs.broken.empty()) {
        section("Not usable");
        for (auto &[dir, why] : g.packs.broken) beginCard("broken" + dir), plain(dir), coloured(g_theme.bad, why), endCard();
    }
    section("While the game runs");
    bool out;
    if (switchRow("inject", "Allow loading mods into the running game", "Counts from the next start. Mods with a program then get a Load it now button here.", g.state->flag("allow_inject", false), out)) g.state->setFlag("allow_inject", out);
}

// ---- sounds ----
static const char kSounds[] = "my.sounds";
static std::vector<std::pair<std::string, std::string>> ownSounds() {
    std::vector<std::pair<std::string, std::string>> out;
    const fs::path dir = g.paths.packs() / kSounds;
    for (auto &f : filesIn(dir)) if (startsWith(f, "sounds/") && endsWith(f, ".wav")) out.push_back({f, readOrEmpty(dir / path8(f))});
    return out;
}
static void writeSounds(const std::vector<std::pair<std::string, std::string>> &files) {
    if (files.empty()) removePack(g.paths.packs(), kSounds), g.state->forget(kSounds);
    else {
        createPack(g.paths.packs(), {{"format", 1}, {"id", kSounds}, {"name", "My sounds"}, {"version", "1.0.0"}, {"sounds", "sounds"}}, files);
        g.state->turn(kSounds, true);
    }
    rescan();
}
static void replaceSound(const std::string &id) {
    pick(Pick::File, "Choose a sound", "Sounds", {"wav", "mp3", "ogg", "flac"}, [id](const std::vector<fs::path> &f) {
        work("sound", [id, file = f[0]](const Report &) -> Then {
            int channels = 0, rate = 0;
            if (!soundId(id, channels, rate)) throw Fail("That is not the id of a sound.");
            const std::string data = wav(converted(readSound(file), channels, rate));
            return [=] {
                try {
                    auto files = ownSounds();
                    const std::string name = "sounds/" + id + ".wav";
                    files.erase(std::remove_if(files.begin(), files.end(), [&](auto &x) { return x.first == name; }), files.end());
                    files.push_back({name, data});
                    writeSounds(files);
                    toast("Replaced. Save, and it is heard from the next start of the game.");
                } catch (const std::exception &e) { toast(e.what(), true); }
            };
        });
    });
}
static void playFile(const fs::path &file) {
    work("listen", [file](const Report &) -> Then {
        const Sound s = readSound(file);
        return [s] { if (!play(s)) toast("No sound device was found.", true); };
    });
}

void pageSounds() {
    bool out;
    if (switchRow("find", "List sounds while I play", "The game's sounds have no names. With this on, Olive writes down which ones it plays, so that you can listen to them here and replace them.", g.state->flag("find_sounds", false), out)) g.state->setFlag("find_sounds", out);
    if (playing()) { if (primary("Stop the sound")) stopPlaying(); }

    const Mod *own = g.packs.find(kSounds);
    std::vector<std::string> mine;
    if (own) for (auto &f : filesIn(own->dir / path8(own->sounds))) if (endsWith(f, ".wav")) mine.push_back(f.substr(0, f.size() - 4));
    section("Your sounds");
    if (own) {
        if (switchRow("use", "Use my sounds", "", g.state->on(kSounds), out)) g.state->turn(kSounds, out);
        for (auto &id : mine) {
            ImGui::PushID(id.c_str());
            beginRow("own", id, "", buttonWidth("Play") + buttonWidth("Remove") + ImGui::GetStyle().ItemSpacing.x);
            if (button("Play")) playFile(own->dir / path8(own->sounds) / (id + ".wav"));
            sameRow();
            if (button("Remove", !g.running)) {
                try {
                    auto files = ownSounds();
                    files.erase(std::remove_if(files.begin(), files.end(), [&](auto &x) { return x.first == "sounds/" + id + ".wav"; }), files.end());
                    writeSounds(files);
                } catch (const std::exception &e) { toast(e.what(), true); }
            }
            endRow();
            ImGui::PopID();
        }
    } else muted("None yet.");
    for (auto &m : g.packs.mods) {
        if (m.sounds.empty() || m.id == kSounds) continue;
        if (switchRow("pack" + m.id, m.name, "A pack with sounds.", g.state->on(m.id), out)) g.state->turn(m.id, out);
    }

    section("Heard in the game", "The last one first.");
    static std::vector<Heard> heard;
    static Clock::time_point next;
    if (Clock::now() > next) heard = heardSounds(g.paths.mods()), next = Clock::now() + std::chrono::seconds(3);
    if (heard.empty()) muted("Nothing yet. Switch the list on, save, and play for a while.");
    size_t n = 0;
    for (auto &h : heard) {
        if (++n > 200) break;
        ImGui::PushID(h.id.c_str());
        char about[80];
        std::snprintf(about, sizeof about, h.times == 1 ? "%.1f seconds, played once" : "%.1f seconds, played %d times", double(h.seconds), h.times);
        const bool has = std::find(mine.begin(), mine.end(), h.id) != mine.end();
        beginRow("heard", h.id, std::string(about) + (has ? ". Replaced." : ""), buttonWidth("Play") + buttonWidth("Replace") + ImGui::GetStyle().ItemSpacing.x);
        const fs::path file = g.paths.mods() / "sounds-heard" / (h.id + ".wav");
        std::error_code ec;
        if (button("Play", fs::exists(file, ec))) playFile(file);
        sameRow();
        if (button("Replace", !g.running)) replaceSound(h.id);
        endRow();
        ImGui::PopID();
    }
    static std::string typed;
    beginCard("by-id");
    plain("Know the id of a sound already?");
    ImGui::SetNextItemWidth(std::min(px(300), ImGui::GetContentRegionAvail().x));
    input("##id", "0123456789abcdef-2-48000", typed);
    beside("Choose its sound");
    int c, r;
    if (button("Choose its sound", soundId(trim(typed), c, r) && !g.running)) replaceSound(trim(typed));
    endCard();
}
