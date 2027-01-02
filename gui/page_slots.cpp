#include "state.h"

#include <algorithm>

static std::string summary(const Setup &s) {
    size_t keys = 0;
    for (auto &v : s.settings) keys += startsWith(v.first, "key:");
    const size_t plainOnes = s.settings.size() - keys;
    std::string t = plainOnes ? std::to_string(plainOnes) + " settings changed" : "usual settings";
    if (keys) t += ", own keys";
    size_t mods = 0;
    if (s.mods.contains("on") && s.mods["on"].is_array()) for (auto &m : s.mods["on"]) mods += m.is_string() && (!s.mods.contains("sky") || m != s.mods["sky"]);
    if (mods) t += ", " + std::to_string(mods) + (mods == 1 ? " mod or sound pack" : " mods or sound packs");
    if (s.mods.contains("sky") && s.mods["sky"].is_string()) {
        const Mod *m = g.packs.find(s.mods["sky"]);
        t += ", sky: " + (m ? m->name : std::string("one that is gone"));
    }
    return t + ".";
}

static void use(const Slot &s) {
    auto go = [id = s.id, name = s.setup.name] {
        if (g.running) return toast("Close the game before you change slots.", true);
        const auto gone = useSlot(g.paths, id, g.config, *g.settings, *g.state, g.packs);
        if (!save()) return;
        g.resolved = resolve(g.packs.mods, *g.state);
        std::string missing;
        for (auto &m : gone) missing += (missing.empty() ? "" : ", ") + m;
        toast(missing.empty() ? name + " is in use." : name + " is in use, without what is not installed any more: " + missing + ".", !missing.empty());
    };
    if (!dirty()) return go();
    Ask a;
    a.title = "Use " + s.setup.name + "?", a.text = "You have changes that are not saved. The slot takes their place.", a.yes = "Use it";
    a.then = [go](const std::string &) { go(); };
    ask(a);
}

void pageSlots() {
    beginCard("keep");
    plain("A slot keeps the sky, sounds, mods and their order, graphics, controls, the in-game look and how Olive looks. Saves of the game are not in it.");
    static std::string name;
    ImGui::SetNextItemWidth(std::min(px(300), ImGui::GetContentRegionAvail().x));
    bool keep = input("##name", "Name of the new slot", name, ImGuiInputTextFlags_EnterReturnsTrue);
    beside("Keep as it is now");
    ImGui::BeginDisabled(trim(name).empty());
    keep |= primary("Keep as it is now");
    ImGui::EndDisabled();
    if (keep && !trim(name).empty()) {
        try {
            Setup s = setupNow();
            s.name = name;
            const std::string id = keepSlot(g.paths, s, g.config.theme);
            g.config.slot = id, g.slots = slots(g.paths);
            save();
            toast(trim(name) + " is kept."), name.clear();
        } catch (const std::exception &e) { toast(e.what(), true); }
    }
    small(std::to_string(g.slots.size()) + " of " + std::to_string(kMostSlots));
    endCard();
    if (g.running) coloured(g_theme.warning, "The game is running. Slots can be used again when it is closed.");
    if (g.slots.empty()) muted("No slots yet.");
    for (auto &s : g.slots) {
        ImGui::PushID(s.id.c_str());
        const bool on = s.id == g.config.slot;
        beginCard("slot");
        big(s.setup.name, 2);
        if (on) ImGui::SameLine(), coloured(g_theme.good, "used last");
        small(summary(s.setup) + " Kept on " + s.when + ".");
        ImGui::BeginDisabled(g.running || s.damaged);
        if (primary("Use")) use(s);
        ImGui::EndDisabled();
        beside("Keep as it is now");
        if (button("Keep as it is now")) {
            Ask a;
            a.title = "Put the setup of now into " + s.setup.name + "?", a.text = "What the slot kept before is replaced.", a.yes = "Replace";
            a.then = [id = s.id, title = s.setup.name](const std::string &) {
                Setup n = setupNow();
                n.name = title;
                keepSlot(g.paths, n, g.config.theme, id);
                g.slots = slots(g.paths), g.config.slot = id, save(), toast(title + " is up to date.");
            };
            ask(a);
        }
        beside("Rename");
        if (button("Rename")) {
            Ask a;
            a.title = "Rename " + s.setup.name, a.label = "New name", a.value = s.setup.name, a.yes = "Rename";
            a.then = [id = s.id](const std::string &to) { renameSlot(g.paths, id, to), g.slots = slots(g.paths); };
            ask(a);
        }
        beside("Copy");
        bool changed = false;
        if (button("Copy")) { try { copySlot(g.paths, s.id), changed = true; } catch (const std::exception &e) { toast(e.what(), true); } }
        beside("Delete");
        if (button("Delete")) {
            Ask a;
            a.title = "Delete " + s.setup.name + "?", a.text = "This cannot be undone. Mods, skies and saves stay.", a.yes = "Delete", a.danger = true;
            a.then = [id = s.id](const std::string &) { deleteSlot(g.paths, id), g.slots = slots(g.paths); };
            ask(a);
        }
        endCard();
        ImGui::PopID();
        if (changed) { g.slots = slots(g.paths); break; }
    }
}

void pageShare() {
    static ShareParts parts;
    static std::string name, pasted;
    static std::unique_ptr<Incoming> in;
    auto read = [](const std::string &t, const fs::path &f) {
        try { in = std::make_unique<Incoming>(readShared(t, f, setupNow(), g.config)); } catch (const std::exception &e) { in.reset(), toast(e.what(), true); }
    };
    if (in) {
        beginCard("incoming");
        big(in->name.empty() ? "A setup you were given" : in->name, 4);
        if (in->changes.empty()) plain("It has nothing that is not set like this already.");
        else plain("Nothing is changed yet. Take out the ticks of what you do not want.");
        std::string group;
        int i = 0;
        for (auto &c : in->changes) {
            if (c.group != group) {
                group = c.group;
                ImGui::Dummy({0, px(3)});
                bool all = std::all_of(in->changes.begin(), in->changes.end(), [&](auto &x) { return x.group != group || x.take; });
                if (tick(group + "##group", &all)) for (auto &x : in->changes) if (x.group == group) x.take = all;
            }
            ImGui::PushID(i++);
            ImGui::Indent(px(22));
            tick(c.what, &c.take);
            ImGui::SameLine();
            muted(c.before.empty() ? c.after : c.before + "  to  " + c.after);
            ImGui::Unindent(px(22));
            ImGui::PopID();
        }
        const auto taken = std::count_if(in->changes.begin(), in->changes.end(), [](auto &c) { return c.take; });
        ImGui::BeginDisabled(!taken || g.running);
        const bool take = primary("Take " + std::to_string(taken) + (taken == 1 ? " change" : " changes") + "###take");
        ImGui::EndDisabled();
        beside("Cancel");
        const bool no = button("Cancel");
        if (g.running) coloured(g_theme.warning, "Close the game first.");
        endCard();
        if (take) {
            try {
                takeShared(*in, g.paths, g.config, *g.settings, *g.state);
                rescan();
                toast("Taken over. Look at it, then save. Discard puts everything back.");
                in.reset();
            } catch (const std::exception &e) { toast(e.what(), true); }
        } else if (no) in.reset();
        return;
    }
    section("Give yours");
    beginCard("give");
    ImGui::SetNextItemWidth(std::min(px(300), ImGui::GetContentRegionAvail().x));
    input("##name", "A name for it", name);
    tick("Graphics", &parts.graphics);
    beside("Controlsmmm"), tick("Controls", &parts.controls);
    beside("In-game lookmmm"), tick("In-game look", &parts.ingame);
    beside("Olive's lookmmm"), tick("Olive's look", &parts.look);
    ImGui::AlignTextToFramePadding(), muted("Only in a file:");
    beside("My skymmm"), tick("My sky", &parts.sky);
    beside("My soundsmmm"), tick("My sounds", &parts.sounds);
    small("Never in it: your folders, your name, your saves, and mods. Share pictures and sounds only when you may.");
    auto mine = [] { Setup s = setupNow(); s.name = trim(name).empty() ? "A setup" : trim(name); return s; };
    if (primary("Copy as text")) {
        try { ImGui::SetClipboardText(shareText(mine(), parts).c_str()), toast("Copied. Your friend pastes it on this page."); } catch (const std::exception &e) { toast(e.what(), true); }
    }
    beside("Save as a file");
    if (button("Save as a file")) {
        const std::string file = (slug(name).empty() ? "setup" : slug(name)) + ".olive-preset";
        pick(Pick::Save, "Save your setup", "Olive setups", {"olive-preset"}, [mine](const std::vector<fs::path> &f) {
            try {
                fs::path to = f[0];
                if (to.extension() != ".olive-preset") to += ".olive-preset";
                shareFile(to, mine(), g.config.theme, g.paths, g.packs, parts);
                toast("Saved as " + text(to.filename()) + ".");
            } catch (const std::exception &e) { toast(e.what(), true); }
        }, file);
    }
    endCard();
    section("Look at one you were given", "You see every change first, and take only what you want.");
    beginCard("take");
    if (primary("Paste it")) {
        const char *c = ImGui::GetClipboardText();
        pasted = c ? c : "";
        read(pasted, {});
    }
    beside("Open a file");
    if (button("Open a file")) pick(Pick::File, "Choose a setup", "Olive setups", {"olive-preset"}, [read](const std::vector<fs::path> &f) { read("", f[0]); });
    small("Text begins with olive: and a file ends in .olive-preset");
    endCard();
    static bool once = false;  // for the pictures of this page in the tests
    if (const std::string t = envText("OLIVE_IMPORT"); !once && !t.empty()) once = true, read(t, {});
}

void pageSaves() {
    bool on;
    const bool mine = hasSaves(g.paths, titleId());
    if (switchRow("copies", "Copy my saves after each save in the game", "The newest copies are kept, so that a damaged or wrong save can be undone.", g.state->flag("save_copies", true), on)) g.state->setFlag("save_copies", on);
    if (switchRow("auto", "Let the game save by itself", "Asks the game to save while you play. New, and not tried with the real game yet.", g.state->autosave(), on)) g.state->setAutosave(on, g.state->autosaveMinutes());
    if (g.state->autosave()) {
        beginRow("minutes", "Every", "", px(200));
        int m = g.state->autosaveMinutes();
        if (ImGui::SliderInt("##minutes", &m, 1, 60, "%d minutes", ImGuiSliderFlags_AlwaysClamp)) g.state->setAutosave(true, m);
        endRow();
    }
    section("Copies");
    static std::vector<SaveCopy> copies;
    static Clock::time_point next;
    if (Clock::now() > next) copies = saveCopies(g.paths), next = Clock::now() + std::chrono::seconds(3);
    if (primary("Copy my saves now###now")) {
        if (!mine) toast("The game has not saved anything yet.", true);
        else work("copy", [p = g.paths, id = titleId()](const Report &) -> Then {
            copySaves(p, id);
            return [] { next = {}, toast("Copied."); };
        });
    }
    beside("Open the folder");
    std::error_code ec;
    if (button("Open the folder", fs::exists(g.paths.saveCopies(), ec))) openOutside(g.paths.saveCopies());
    if (copies.empty()) muted("No copies yet.");
    for (size_t i = 0; i < copies.size() && i < 100; i++) {
        const auto &c = copies[i];
        ImGui::PushID(int(i));
        beginRow("copy", c.when, "By " + c.by + ", " + sizeText(c.size), buttonWidth("Put back"));
        if (button("Put back", !g.running && !working("restore"))) {
            Ask a;
            a.title = "Put back the saves of " + c.when + "?", a.text = "What you have now is copied first, so this can be undone.", a.yes = "Put back";
            a.then = [file = c.file](const std::string &) {
                work("restore", [p = g.paths, id = titleId(), file](const Report &) -> Then {
                    if (gameRunning()) throw Fail("Close the game first.");
                    restoreSaves(p, id, file);
                    return [] { next = {}, toast("Your saves are back as they were then."); };
                });
            };
            ask(a);
        }
        endRow();
        ImGui::PopID();
    }
}
