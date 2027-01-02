#include "settings.h"

#include "json.hpp"

#include <algorithm>

using nlohmann::json;

static const char kList[] =
#include "settings_list.inc"
    ;

// Old names of keys in settings.ini, as the engine still reads them.
static const std::pair<const char *, const char *> kRenamed[] = {
    {"lod_scale", "object_detail_distance"}, {"tex_lod_scale_global", "texture_distance_all"},
    {"tex_lod_scale_mat_high", "texture_distance_high_mat"}, {"tex_lod_scale_mat_med", "texture_distance_medium_mat"},
    {"tex_lod_scale_mat_low", "texture_distance_low_mat"}, {"tex_lod_scale_buildings", "texture_distance_buildings"},
    {"tex_lod_scale_objects", "texture_distance_objects"}, {"tex_lod_scale_hd", "texture_distance_hd_models"},
    {"tex_lod_scale_orphan_hd", "texture_distance_lone_hd"}, {"tex_lod_scale_lod", "texture_distance_distant"},
    {"tex_lod_scale_slod1", "texture_distance_far_1"}, {"tex_lod_scale_slod2", "texture_distance_far_2"},
    {"tex_lod_scale_slod3", "texture_distance_far_3"}, {"tex_lod_scale_slod4", "texture_distance_far_4"},
    {"max_tex_upgrades_per_frame", "texture_upgrades_a_frame"}, {"decoration_resolution_shift", "decoration_texture_shift"},
    {"manual_mip_bias", "texture_level_bias"}, {"ped_max_texture_quality", "people_texture_limit"},
    {"ped_prop_max_texture_quality", "people_props_texture_limit"}, {"vehicle_max_texture_quality", "vehicle_texture_limit"},
    {"weapon_max_texture_quality", "weapon_texture_limit"}};

const Option *SettingsList::find(const std::string &key) const {
    for (auto &o : options) if (o.key == key) return &o;
    return nullptr;
}

const SettingsList &settingsList() {
    static const SettingsList list = [] {
        SettingsList l;
        const json j = json::parse(kList);
        auto str = [](const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); };
        for (auto &o : j.at("options")) {
            Option x;
            x.tab = str(o["tab"]), x.section = str(o["section"]), x.key = str(o["key"]), x.file = str(o["file"]);
            x.label = str(o["label"]), x.about = str(o["about"]), x.usual = str(o["default"]), x.env = str(o["env"]);
            x.advanced = o["advanced"], x.restart = o["restart"];
            for (auto &v : o["values"]) x.values.push_back({str(v[0]), str(v[1])});
            // Three rows of F10 are buttons for the running game, not settings.
            if (x.key != "graphics_preset" && x.key != "high_end_preset" && x.key != "panel_shown") l.options.push_back(std::move(x));
        }
        // F10 keeps its own size in the same file as the window mode, without a row for it.
        Option menu;
        menu.tab = "In-game", menu.section = "F10 menu", menu.key = "text", menu.file = "menu_style.ini", menu.label = "F10 menu size", menu.usual = "100", menu.restart = true;
        for (int n = 50; n <= 200; n += 5) menu.values.push_back({std::to_string(n), std::to_string(n) + "%"});
        l.options.push_back(menu);
        auto action = [&](const json &a) {
            Action x;
            if (!a.is_object()) return x;
            x.key = str(a["key"]), x.usual = str(a["default"]);
            for (auto &n : a["aliases"]) x.aliases.push_back(str(n));
            return x;
        };
        for (auto &b : j.at("binds")) {
            Bind x;
            x.scene = str(b["scene"]), x.section = str(b["section"]), x.label = str(b["label"]), x.twice = b["twice"];
            for (auto &a : b["actions"]) x.actions.push_back(action(a));
            if (b["axis"].is_object()) x.axis = action(b["axis"]["action"]), x.minus = b["axis"]["minus"];
            l.binds.push_back(std::move(x));
        }
        for (auto &p : j.at("pad")) {
            PadKey x;
            x.key = str(p["key"]), x.label = str(p["label"]), x.about = str(p["about"]), x.usual = str(p["default"]), x.classic = str(p["classic"]);
            for (auto &n : p["aliases"]) x.aliases.push_back(str(n));
            l.pad.push_back(std::move(x));
        }
        for (auto &k : j.at("keys")) l.keys.push_back(str(k));
        return l;
    }();
    return list;
}

static std::string now(const std::string &key) {
    for (auto &[old, name] : kRenamed) if (key == old) return name;
    return key;
}

Lines::Lines(Kind kind, const fs::path &file) : kind_(kind), file_(file) {
    std::error_code ec;
    if (!fs::exists(file, ec)) return;
    if (!readFile(file, before_, 8u << 20)) throw Fail("Could not read " + ::text(file) + ".");
    if (!isUtf8(before_)) throw Fail(::text(file) + " is not UTF-8 text, so Olive leaves it alone.");
    std::string rest = before_;
    if (startsWith(rest, "\xEF\xBB\xBF")) bom_ = rest.substr(0, 3), rest = rest.substr(3);
    for (size_t at = 0; at < rest.size();) {
        const size_t end = std::min(rest.find('\n', at), rest.size() - 1) + 1;
        lines_.push_back(rest.substr(at, end - at));
        at = end;
    }
}

bool Lines::entry(const std::string &line, std::string &key, size_t &from, size_t &to) const {
    size_t end = line.find_last_not_of("\r\n");
    end = end == std::string::npos ? 0 : end + 1;
    const size_t first = line.find_first_not_of(" \t");
    if (first >= end || (kind_ != Menu && std::string(";#[").find(line[first]) != std::string::npos)) return false;
    const size_t eq = line.find('=');
    if (eq == std::string::npos || eq >= end) return false;
    key = trim(line.substr(0, eq));
    from = std::min(line.find_first_not_of(" \t", eq + 1), end);
    if (kind_ != Menu) {
        size_t look = from;
        if (from < end && line[from] == '"' && line.find('"', from + 1) != std::string::npos) look = line.find('"', from + 1) + 1;
        end = std::min(end, line.find_first_of(";#", look));
    }
    while (end > from && (line[end - 1] == ' ' || line[end - 1] == '\t')) end--;
    to = end;
    if (kind_ == Settings) key = now(key);
    else if (kind_ != Menu) key = lower(key);
    return true;
}

bool Lines::has(const std::string &key) const {
    std::string k;
    size_t a, b;
    for (auto &l : lines_) if (entry(l, k, a, b) && k == key) return true;
    return false;
}
std::string Lines::get(const std::string &key) const {
    std::string k, value;
    size_t a, b;
    for (auto &l : lines_)
        if (entry(l, k, a, b) && k == key) {
            value = l.substr(a, b - a);
            if (value.size() > 1 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        }
    return value;
}
void Lines::insert(size_t at, const std::string &line) {
    size_t crlf = 0;
    for (auto &l : lines_) crlf += endsWith(l, "\r\n");
    const std::string end = crlf * 2 > lines_.size() ? "\r\n" : "\n";
    if (at && lines_[at - 1].back() != '\n') lines_[at - 1] += end;
    lines_.insert(lines_.begin() + std::ptrdiff_t(at), line + end);
}
void Lines::set(const std::string &key, const std::string &value) {
    std::string k;
    size_t a, b;
    for (size_t i = lines_.size(); i-- > 0;)
        if (entry(lines_[i], k, a, b) && k == key) {
            lines_[i].replace(a, b - a, value);
            return;
        }
    const std::string line = key + " = " + value;
    if (kind_ != Settings) return insert(lines_.size(), line);
    // The engine writes its own full file around the choices when it finds this line.
    if (lines_.empty()) insert(0, "; Written by Olive before the first start.");
    size_t head = lines_.size();
    for (size_t i = 0; i < lines_.size(); i++) if (trim(lines_[i]) == "[picture]") { head = i; break; }
    if (head == lines_.size()) {
        insert(head, "");
        insert(head + 1, "[picture]");
        head++;
    }
    size_t after = head;
    for (size_t i = head + 1; i < lines_.size() && !startsWith(trim(lines_[i]), "["); i++) if (entry(lines_[i], k, a, b)) after = i;
    insert(after + 1, line);
}
void Lines::remove(const std::string &key) {
    std::string k;
    size_t a, b;
    lines_.erase(std::remove_if(lines_.begin(), lines_.end(), [&](const std::string &l) { return entry(l, k, a, b) && k == key; }), lines_.end());
}
std::string Lines::text() const {
    std::string out = bom_;
    for (auto &l : lines_) out += l;
    return out;
}
void Lines::save() {
    const std::string t = text();
    if (t == before_) return;
    writeWhole(file_, t);
    before_ = t;
}

// --- keys --------------------------------------------------------------------------------

// The engine has more than one name for some keys; files written by hand use them all.
static std::string usualName(const std::string &key) {
    static const std::map<std::string, std::string> names = [] {
        std::map<std::string, std::string> m;
        for (auto &n : settingsList().keys) m[lower(n)] = n;
        for (auto &[to, others] : std::initializer_list<std::pair<const char *, const char *>>{
                 {"Mouse1", "lmb leftmouse"}, {"Mouse2", "rmb rightmouse"}, {"Mouse3", "mmb"}, {"Mouse4", "xbutton1"}, {"Mouse5", "xbutton2"}, {"Space", "spacebar"},
                 {"LShift", "left_shift leftshift"}, {"RShift", "right_shift rightshift"}, {"Ctrl", "cntrl control"}, {"LCtrl", "lcontrol left_ctrl leftctrl"},
                 {"RCtrl", "rcontrol right_ctrl rightctrl"}, {"Alt", "menu"}, {"LAlt", "lmenu left_alt leftalt"}, {"RAlt", "rmenu right_alt rightalt"}, {"Enter", "return"},
                 {"Esc", "escape"}, {"Backspace", "back"}, {"Up", "arrow_up"}, {"Down", "arrow_down"}, {"Left", "arrow_left"}, {"Right", "arrow_right"}, {"CapsLock", "caps"},
                 {"Insert", "ins"}, {"Delete", "del"}, {"PageUp", "pgup"}, {"PageDown", "pgdn"}, {"NumMultiply", "numpadmultiply num*"}, {"NumAdd", "numpadadd numplus num+"},
                 {"NumSubtract", "numpadsubtract numminus num-"}, {"NumDecimal", "numpaddecimal num."}, {"NumDivide", "numpaddivide num/"}, {"Minus", "-"}, {"Equals", "plus ="},
                 {"Period", "dot ."}, {"Slash", "/"}, {"LBracket", "["}, {"RBracket", "]"}, {"Backslash", "\\"}, {"Grave", "tilde `"}, {"Quote", "'"}})
            for (auto &o : split(others, ' ')) m[o] = to;
        for (char c = '0'; c <= '9'; c++) m[std::string("numpad") + c] = std::string("Num") + c;
        return m;
    }();
    const bool half = key.size() > 1 && key[0] == '-';  // of an axis
    const auto it = names.find(lower(half ? trim(key.substr(1)) : key));
    return it == names.end() ? key : (half ? "-" : "") + it->second;
}
static std::vector<std::string> keyNames(const std::string &keys) {
    std::vector<std::string> out;
    for (auto &k : split(keys, ',')) if (std::string t = trim(k); !t.empty() && lower(t) != "none" && lower(t) != "unbound") out.push_back(usualName(t));
    return out;
}
static std::string joined(const std::vector<std::string> &keys) {
    std::string out;
    for (auto &k : keys) out += (out.empty() ? "" : ", ") + k;
    return out.empty() ? "none" : out;
}
std::string checkKeys(const std::string &keys) {
    std::vector<std::string> out;
    for (auto &k : keyNames(keys)) {
        const auto &all = settingsList().keys;
        const std::string found = std::find(all.begin(), all.end(), k) == all.end() ? "" : k;
        if (found.empty()) throw Fail("\"" + k + "\" is not a key Olive knows.");
        if (std::find(out.begin(), out.end(), found) == out.end()) out.push_back(found);
    }
    if (out.size() > 4) throw Fail("Four keys for one action is the most.");
    return joined(out);
}

GameSettings::GameSettings(const Paths &p, const std::string &id)
    : settings_(Lines::Settings, p.data / id / "settings.ini"), menu_(Lines::Menu, p.data / id / "menu_style.ini"), controls_(Lines::Controls, p.controls()) {
    for (auto &line : split(readOrEmpty(p.variables, 1 << 20), '\n')) {
        const std::string l = trim(line);
        const size_t eq = l.find('=');
        if (startsWith(l, "LARP_") && eq != std::string::npos && !trim(l.substr(eq + 1)).empty()) fixed_.insert(trim(l.substr(0, eq)));
    }
}

Lines &GameSettings::file(const Option &o) { return o.file == "settings.ini" ? settings_ : o.file == "menu_style.ini" ? menu_ : controls_; }
const Lines &GameSettings::file(const Option &o) const { return const_cast<GameSettings *>(this)->file(o); }

std::string GameSettings::fixedBy(const Option &o) const {
    if (o.env.empty()) return "";
#ifndef _WIN32  // the start on Windows clears them first
    if (!envText(o.env.c_str()).empty()) return o.env;
#endif
    return fixed_.count(o.env) ? o.env : "";
}

std::string GameSettings::get(const Option &o) const {
    const std::string v = file(o).get(o.key);
    if (v == o.usual || lower(v) == "default") return "";
    return v;
}
void GameSettings::set(const Option &o, const std::string &value) {
    if (value == get(o)) return;
    if (!value.empty() && value != o.usual) file(o).set(o.key, value);
    else if (o.file == "settings.ini") { if (settings_.has(o.key)) settings_.set(o.key, "default"); }
    else file(o).remove(o.key);
}

std::string GameSettings::action(const Action &a) const {
    for (auto *name : {&a.key}) if (controls_.has(*name)) return controls_.get(*name);
    for (auto &name : a.aliases) if (controls_.has(name)) return controls_.get(name);
    return a.usual;
}
void GameSettings::setAction(const Action &a, const std::string &value) {
    for (auto &name : a.aliases) controls_.remove(name);
    if (value == a.usual) controls_.remove(a.key);
    else controls_.set(a.key, value);
}

std::string GameSettings::get(const Bind &b) const {
    if (!b.actions.empty()) return joined(keyNames(action(b.actions[0])));
    std::vector<std::string> out;
    for (auto &k : keyNames(action(b.axis))) if ((k[0] == '-') == b.minus) out.push_back(b.minus ? trim(k.substr(1)) : k);
    return joined(out);
}
void GameSettings::set(const Bind &b, const std::string &given) {
    const std::string keys = checkKeys(given);
    for (auto &a : b.actions) setAction(a, keys == joined(keyNames(a.usual)) ? a.usual : keys);
    if (b.axis.key.empty()) return;
    std::vector<std::string> plus, minus;
    for (auto &k : keyNames(action(b.axis))) (k[0] == '-' ? minus : plus).push_back(k);
    auto &half = b.minus ? minus : plus;
    half.clear();
    for (auto &k : keyNames(keys)) half.push_back((b.minus ? "-" : "") + k);
    plus.insert(plus.end(), minus.begin(), minus.end());
    const std::string all = joined(plus);
    setAction(b.axis, all == joined(keyNames(b.axis.usual)) ? b.axis.usual : all);
}
bool GameSettings::usual(const Bind &b) const {
    for (auto &a : b.actions) if (joined(keyNames(action(a))) != joined(keyNames(a.usual))) return false;
    return b.axis.key.empty() || joined(keyNames(action(b.axis))) == joined(keyNames(b.axis.usual));
}

std::string GameSettings::profile() const {
    const std::string p = lower(controls_.get("profile"));
    return p == "classic" || p == "custom" ? p : "modern";
}
void GameSettings::setProfile(const std::string &name) {
    if (name == profile()) return;
    if (name == "custom") {
        // A layout of one's own begins as the one in use, every key written down.
        Values have;
        for (auto &k : settingsList().pad) have[k.key] = get(k);
        for (auto &k : settingsList().pad) {
            for (auto &n : k.aliases) controls_.remove(n);
            controls_.set(k.key, have[k.key]);
        }
    }
    if (name == "modern") controls_.remove("profile");
    else controls_.set("profile", name);
}
std::string GameSettings::get(const PadKey &k) const {
    const std::string p = profile();
    if (p == "custom") {
        if (controls_.has(k.key)) return joined(keyNames(controls_.get(k.key)));
        for (auto &n : k.aliases) if (controls_.has(n)) return joined(keyNames(controls_.get(n)));
    }
    return joined(keyNames(p == "classic" ? k.classic : k.usual));
}
void GameSettings::set(const PadKey &k, const std::string &given) {
    const std::string keys = checkKeys(given);
    if (keys == get(k)) return;
    setProfile("custom");
    for (auto &n : k.aliases) controls_.remove(n);
    controls_.set(k.key, keys);
}
void GameSettings::resetKeys() {
    for (auto &b : settingsList().binds) {
        for (auto &a : b.actions) setAction(a, a.usual);
        if (!b.axis.key.empty()) setAction(b.axis, b.axis.usual);
    }
    for (auto &k : settingsList().pad) {
        controls_.remove(k.key);
        for (auto &n : k.aliases) controls_.remove(n);
    }
    controls_.remove("profile");
}

Values GameSettings::all() const {
    Values out;
    for (auto &o : settingsList().options) if (std::string v = get(o); !v.empty()) out[o.key] = v;
    for (auto &b : settingsList().binds)
        if (!usual(b)) {
            for (auto &a : b.actions) if (action(a) != a.usual) out["key:" + a.key] = action(a);
            if (!b.axis.key.empty() && action(b.axis) != b.axis.usual) out["key:" + b.axis.key] = action(b.axis);
        }
    if (profile() != "modern") out["key:profile"] = profile();
    if (profile() == "custom") for (auto &k : settingsList().pad) out["key:" + k.key] = get(k);
    return out;
}

bool typedRate(const std::string &key, const std::string &value) {
    return key == "frame_rate" && !value.empty() && value.size() <= 4 && value.find_first_not_of("0123456789") == std::string::npos &&
           std::stoi(value) >= 10 && std::stoi(value) <= 1000;
}

int GameSettings::put(const Values &values, bool resetRest, bool own) {
    // Checked first, so that a wrong one changes nothing by half.
    Values good;
    auto keysOk = [own](const std::string &v) {
        if (own) return !v.empty() && v.find_first_of("\r\n#") == std::string::npos;
        try {
            for (auto &k : keyNames(v)) checkKeys(k[0] == '-' ? k.substr(1) : k);
            return keyNames(v).size() <= 8 && v.find_first_of("\r\n;#=") == std::string::npos;
        } catch (const Fail &) { return false; }
    };
    std::map<std::string, const Action *> actions;
    std::set<std::string> pads;
    for (auto &b : settingsList().binds) {
        for (auto &a : b.actions) actions[a.key] = &a;
        if (!b.axis.key.empty()) actions[b.axis.key] = &b.axis;
    }
    for (auto &k : settingsList().pad) pads.insert(k.key);
    for (auto &[key, value] : values) {
        if (const Option *o = settingsList().find(key)) {
            if (typedRate(key, value) || std::any_of(o->values.begin(), o->values.end(), [&](auto &v) { return v.first == value; }) ||
                (own && !value.empty() && value.find_first_of("\r\n;#\"") == std::string::npos)) good[key] = value;
        } else if (startsWith(key, "key:")) {
            const std::string k = key.substr(4);
            if (k == "profile" ? value == "classic" || value == "custom" : (actions.count(k) || pads.count(k)) && keysOk(value)) good[key] = value;
        }
    }
    if (resetRest) {
        for (auto &o : settingsList().options) set(o, "");
        resetKeys();
    }
    if (good.count("key:profile")) setProfile(good["key:profile"]);
    for (auto &[key, value] : good) {
        if (const Option *o = settingsList().find(key)) set(*o, value);
        else if (actions.count(key.substr(4))) setAction(*actions[key.substr(4)], value);
        else if (pads.count(key.substr(4)) && profile() == "custom") controls_.set(key.substr(4), joined(keyNames(value)));
    }
    return int(values.size() - good.size());
}

bool GameSettings::outside() const { return settings_.outside() || menu_.outside() || controls_.outside(); }
bool GameSettings::changed() const { return settings_.changed() || menu_.changed() || controls_.changed(); }
void GameSettings::save() {
    settings_.save();
    menu_.save();
    controls_.save();
}
