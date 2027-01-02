#include "state.h"

#include <algorithm>

static std::string shownValue(const Option &o, const std::string &v) {
    if (v.empty() || v == o.usual) {
        for (auto &x : o.values) if (x.first == o.usual) return "Usual (" + x.second + ")";
        return o.usual.empty() || o.usual == "default" ? "Usual" : "Usual (" + o.usual + ")";
    }
    for (auto &x : o.values) if (x.first == v) return x.second;
    return v;
}

void optionRow(const Option &o) {
    const std::string now = g.settings->get(o), fixed = g.settings->fixedBy(o);
    std::string about = o.about;
    if (o.restart) about += about.empty() ? "Takes effect at the next start." : " Takes effect at the next start.";
    if (!fixed.empty()) about += " Set by the variable " + fixed + ", which wins over this.";
    beginRow(o.key, o.label, about, px(210));
    ImGui::BeginDisabled(!fixed.empty());
    if (ImGui::BeginCombo("##value", shownValue(o, now).c_str())) {
        if (ImGui::Selectable(shownValue(o, "").c_str(), now.empty())) g.settings->set(o, "");
        for (auto &v : o.values) {
            if (v.first == o.usual) continue;
            const bool on = v.first == now;
            if (ImGui::Selectable((v.second + "##" + v.first).c_str(), on)) g.settings->set(o, v.first);
            if (on) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    endRow();
}

static void presetCards() {
    section("Presets", "Chosen for your card. Each one shows what it changes before it does.");
    const float room = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
    const int across = room > px(600) ? 3 : 1;
    const float w = (room - gap * float(across - 1)) / float(across);
    int i = 0;
    for (auto &p : presets()) {
        if (i++ % across) ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(g_theme.card, g_theme.panels));
        ImGui::BeginChild(p.id, {w, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
        big(p.name, 2);
        small(p.about);
        if (button("Look at it")) {
            auto values = std::make_shared<Values>(presetValues(p.id, g.card));
            for (auto it = values->begin(); it != values->end();) {
                const Option *o = settingsList().find(it->first);
                if (!o || g.settings->get(*o) == it->second) it = values->erase(it);
                else ++it;
            }
            Ask a;
            a.title = p.name;
            if (values->empty()) a.text = "Everything is set like this already.", a.yes.clear(), a.no = "Close";
            else {
                a.text = "These settings change. The others stay as they are.", a.yes = "Use it";
                a.body = [values] {
                    ImGui::BeginChild("list", {0, std::min(px(300), float(values->size()) * ImGui::GetTextLineHeightWithSpacing() + px(20))}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
                    if (ImGui::BeginTable("changes", 3, ImGuiTableFlags_SizingStretchProp)) {
                        for (auto &[k, v] : *values) {
                            const Option *o = settingsList().find(k);
                            ImGui::TableNextColumn(), plain(o->label);
                            ImGui::TableNextColumn(), muted(shownValue(*o, g.settings->get(*o)));
                            ImGui::TableNextColumn(), plain(shownValue(*o, v));
                        }
                        ImGui::EndTable();
                    }
                    ImGui::EndChild();
                };
                a.then = [values, name = std::string(p.name)](const std::string &) { g.settings->put(*values, false), toast(name + " is set. Save to keep it."); };
            }
            ask(a);
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
}

static void frameRate() {
    const Option *o = settingsList().find("frame_rate");
    if (!o) return;
    const std::string now = g.settings->get(*o), fixed = g.settings->fixedBy(*o);
    section("Frame limit");
    beginCard("fps");
    muted(fixed.empty() ? "A limit you can always hold feels smoother than one that jumps, and keeps the PC cooler." : "Set by the variable " + fixed + ", which wins over this.");
    ImGui::BeginDisabled(!fixed.empty());
    bool first = true;
    for (auto &[value, name] : std::vector<std::pair<std::string, std::string>>{{"", "Usual"}, {"30", "30"}, {"60", "60"}, {"90", "90"}, {"120", "120"}, {"144", "144"}, {"165", "165"}, {"240", "240"}, {"unlimited", "No limit"}}) {
        if (!first) beside(name);
        first = false;
        if (value == now ? primary(name) : button(name)) g.settings->set(*o, value);
    }
    beside("mmmmmm");
    static std::string typed, last = "-";
    if (now != last) last = now, typed = typedRate("frame_rate", now) ? now : "";
    ImGui::SetNextItemWidth(px(110));
    if (input("##typed", "or type one", typed, ImGuiInputTextFlags_CharsDecimal) && typedRate("frame_rate", typed)) g.settings->set(*o, typed), last = typed;
    if (!typed.empty() && !typedRate("frame_rate", typed)) coloured(g_theme.warning, "A number from 10 to 1000.");
    ImGui::EndDisabled();
    endCard();
}

void pageGraphics() {
    static std::string search, tab = "Display";
    static bool all = false, changed = false;
    if (search.empty() && !changed) presetCards(), frameRate();
    section("Every setting");
    ImGui::SetNextItemWidth(std::min(px(320), ImGui::GetContentRegionAvail().x));
    input("##search", "Search", search);
    beside("Changed onlymmm");
    tick("Changed only", &changed);
    beside("Advancedmmm");
    tick("Advanced", &all);

    std::vector<std::string> tabs;
    for (auto &o : settingsList().options)
        if (o.tab != "Controls" && o.tab != "In-game" && std::find(tabs.begin(), tabs.end(), o.tab) == tabs.end()) tabs.push_back(o.tab);
    const bool everywhere = !search.empty() || changed;
    if (!everywhere) {
        bool first = true;
        for (auto &t : tabs) {
            const std::string name = t == "LARP Config" ? "Other" : t;
            if (!first) beside(name);
            first = false;
            if (t == tab ? primary(name) : button(name)) tab = t;
        }
    }
    std::string last;
    int shown = 0, hidden = 0;
    const std::string want = lower(search);
    for (auto &o : settingsList().options) {
        if (o.key == "frame_rate" && !everywhere) continue;
        if (!everywhere && o.tab != tab) continue;
        if (!search.empty() && lower(o.label + " " + o.about + " " + o.section + " " + o.key).find(want) == std::string::npos) continue;
        if (changed && g.settings->get(o).empty()) continue;
        if (o.advanced && !all && !everywhere) { hidden++; continue; }
        const std::string head = everywhere ? (o.tab == "LARP Config" ? "Other" : o.tab) + ": " + o.section : o.section;
        if (head != last) section(head), last = head;
        optionRow(o);
        shown++;
    }
    if (!shown) muted(changed ? "Everything is at its usual value." : "Nothing is called that.");
    if (hidden) muted(std::to_string(hidden) + " more with Advanced.");
}

// ---- controls ----
struct Target {
    const Bind *bind = nullptr;
    const PadKey *pad = nullptr;
};
static std::string keyPressed() {
    static const std::vector<std::pair<ImGuiKey, const char *>> names = {
        {ImGuiKey_LeftArrow, "Left"}, {ImGuiKey_RightArrow, "Right"}, {ImGuiKey_UpArrow, "Up"}, {ImGuiKey_DownArrow, "Down"}, {ImGuiKey_PageUp, "PageUp"},
        {ImGuiKey_PageDown, "PageDown"}, {ImGuiKey_Home, "Home"}, {ImGuiKey_End, "End"}, {ImGuiKey_Insert, "Insert"}, {ImGuiKey_Delete, "Delete"},
        {ImGuiKey_Backspace, "Backspace"}, {ImGuiKey_Space, "Space"}, {ImGuiKey_Enter, "Enter"}, {ImGuiKey_Tab, "Tab"}, {ImGuiKey_LeftCtrl, "LCtrl"},
        {ImGuiKey_LeftShift, "LShift"}, {ImGuiKey_LeftAlt, "LAlt"}, {ImGuiKey_RightCtrl, "RCtrl"}, {ImGuiKey_RightShift, "RShift"}, {ImGuiKey_RightAlt, "RAlt"},
        {ImGuiKey_Apostrophe, "Quote"}, {ImGuiKey_Comma, "Comma"}, {ImGuiKey_Minus, "Minus"}, {ImGuiKey_Period, "Period"}, {ImGuiKey_Slash, "Slash"},
        {ImGuiKey_Semicolon, "Semicolon"}, {ImGuiKey_Equal, "Equals"}, {ImGuiKey_LeftBracket, "LBracket"}, {ImGuiKey_Backslash, "Backslash"},
        {ImGuiKey_RightBracket, "RBracket"}, {ImGuiKey_GraveAccent, "Grave"}, {ImGuiKey_CapsLock, "CapsLock"}, {ImGuiKey_KeypadDecimal, "NumDecimal"},
        {ImGuiKey_KeypadDivide, "NumDivide"}, {ImGuiKey_KeypadMultiply, "NumMultiply"}, {ImGuiKey_KeypadSubtract, "NumSubtract"}, {ImGuiKey_KeypadAdd, "NumAdd"}};
    for (auto &[key, name] : names) if (ImGui::IsKeyPressed(key, false)) return name;
    for (int i = 0; i < 26; i++) if (ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_A + i), false)) return std::string(1, char('A' + i));
    for (int i = 0; i < 10; i++) {
        if (ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_0 + i), false)) return std::to_string(i);
        if (ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_Keypad0 + i), false)) return "Num" + std::to_string(i);
    }
    for (int i = 0; i < 12; i++) if (ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_F1 + i), false)) return "F" + std::to_string(i + 1);
    if (!ImGui::IsAnyItemHovered())
        for (int i = 0; i < 5; i++) if (ImGui::IsMouseClicked(i)) return "Mouse" + std::to_string(i + 1);
    const float wheel = ImGui::GetIO().MouseWheel;
    return wheel > 0 ? "WheelUp" : wheel < 0 ? "WheelDown" : "";
}
static std::string keysOf(const Target &t) { return t.bind ? g.settings->get(*t.bind) : g.settings->get(*t.pad); }
static void setKeys(const Target &t, const std::string &keys) {
    try {
        if (t.bind) g.settings->set(*t.bind, keys);
        else g.settings->set(*t.pad, keys);
    } catch (const std::exception &e) { toast(e.what(), true); }
}
static void askKeys(const Target &t) {
    struct Now { bool add = false, type = false, done = false; std::string typed; int frames = 0; };
    auto now = std::make_shared<Now>();
    now->typed = keysOf(t);
    Ask a;
    a.title = t.bind ? t.bind->label : t.pad->label;
    a.yes.clear(), a.no = "Close";
    a.body = [t, now] {
        const std::string keys = keysOf(t);
        plain("Now: " + keys);
        if (now->type) {
            muted("Names with commas between them, for example W, Up. None for no key.");
            ImGui::SetNextItemWidth(-1);
            if (input("##typed", "", now->typed, ImGuiInputTextFlags_EnterReturnsTrue) | ImGui::Button("Use these")) setKeys(t, now->typed), now->type = false;
            return;
        }
        ImGui::BeginChild("press", {0, px(64)}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
        big("Press a key or mouse button", 2);
        ImGui::EndChild();
        tick("Keep the keys it has and add this one", &now->add);
        if (button("No key")) setKeys(t, "none");
        beside("Usual key");
        if (button("Usual key")) setKeys(t, t.bind ? [&] { GameSettings fresh(g.paths, "-"); fresh.resetKeys(); return fresh.get(*t.bind); }() : g.settings->profile() == "classic" ? t.pad->classic : t.pad->usual);
        beside("Type it");
        if (button("Type it")) now->type = true, now->typed = keys;
        // The press that opened this does not count.
        if (++now->frames < 3) return;
        const std::string key = keyPressed();
        if (!key.empty()) setKeys(t, now->add && keys != "none" ? keys + ", " + key : key);
    };
    ask(a);
}

void pageControls() {
    section("Mouse and controller");
    std::string last;
    static bool all = false;
    for (auto &o : settingsList().options) {
        if (o.tab != "Controls" || (o.advanced && !all)) continue;
        if (o.section != last) ImGui::Dummy({0, px(3)}), muted(o.section), last = o.section;
        optionRow(o);
    }
    tick("Show advanced ones", &all);

    section("Keys", "Press a key's button to change it. Two things in one place may share a key only when the game does so itself.");
    static std::string search;
    ImGui::SetNextItemWidth(std::min(px(320), ImGui::GetContentRegionAvail().x));
    input("##search", "Search, or a key like F", search);
    beside("Set all keys back");
    if (button("Set all keys back")) {
        Ask a;
        a.title = "Set all keys back?", a.text = "Every key gets its usual place again, also those for the controller's buttons.", a.yes = "Set back";
        a.then = [](const std::string &) { g.settings->resetKeys(); };
        ask(a);
    }
    const std::string want = lower(search);
    const float w = px(170);
    std::map<std::string, std::map<std::string, std::vector<const Bind *>>> users;
    for (auto &b : settingsList().binds)
        for (auto &k : split(g.settings->get(b), ',')) if (trim(k) != "none") users[b.scene][trim(k)].push_back(&b);
    auto hit = [&](const std::string &name, const std::string &keys) {
        if (want.empty() || lower(name).find(want) != std::string::npos) return true;
        for (auto &k : split(keys, ',')) if (lower(trim(k)) == want) return true;
        return false;
    };
    last.clear();
    int id = 0;
    for (auto &b : settingsList().binds) {
        id++;
        const std::string keys = g.settings->get(b);
        if (!hit(b.scene + " " + b.section + " " + b.label, keys)) continue;
        if (b.scene != last) section(b.scene), last = b.scene;
        std::string about = b.twice ? "Pressed twice." : "";
        if (!g.settings->usual(b))
            for (auto &k : split(keys, ','))
                for (auto *other : users[b.scene][trim(k)]) if (other != &b) about += (about.empty() ? "" : " ") + trim(k) + " is also: " + other->label + ".";
        beginRow("bind" + std::to_string(id), b.label, about, w);
        if (ImGui::Button((shorten(keys, w - px(20)) + "###key").c_str(), {w, 0})) askKeys({&b, nullptr});
        endRow();
    }
    section("Keys as controller buttons", "For the parts of the game that only know a controller.");
    beginRow("profile", "Layout", "", px(210));
    const std::string profile = g.settings->profile();
    if (ImGui::BeginCombo("##profile", profile == "custom" ? "Your own" : profile == "classic" ? "Classic" : "Modern")) {
        for (const char *p : {"modern", "classic"}) if (ImGui::Selectable(std::string(p) == "modern" ? "Modern" : "Classic", profile == p)) g.settings->setProfile(p);
        ImGui::EndCombo();
    }
    endRow();
    for (auto &k : settingsList().pad) {
        const std::string keys = g.settings->get(k);
        if (!hit(k.label, keys)) continue;
        beginRow("pad" + k.key, k.label, k.about, w);
        if (ImGui::Button((shorten(keys, w - px(20)) + "###key").c_str(), {w, 0})) askKeys({nullptr, &k});
        endRow();
    }
}
