#include "packs.h"

#include "safejson.h"
#include "zip.h"

#include <algorithm>
#include <cmath>
#include <set>

static const int kLarp[3] = {1, 4, 3};  // what the engine was made from; mods ask for it

static std::string str(const Json &j, const char *key) { return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : ""; }

static bool version(const std::string &given, int (&out)[3]) {
    std::string t = trim(given);
    while (startsWith(t, "v")) t = t.substr(1);
    const auto parts = split(t, '.');
    if (parts.size() > 3) return false;
    out[0] = out[1] = out[2] = 0;
    for (size_t i = 0; i < parts.size(); i++) {
        if (parts[i].empty() || parts[i].size() > 9 || parts[i].find_first_not_of("0123456789") != std::string::npos) return false;
        out[i] = std::stoi(parts[i]);
    }
    return true;
}
// 1 yes, 0 no, -1 cannot be read
static int fits(const std::string &given, const int (&have)[3]) {
    const std::string wanted = trim(given);
    if (wanted.empty() || wanted == "*") return 1;
    int v[3];
    const bool least = startsWith(wanted, ">=");
    if (!version(least ? wanted.substr(2) : wanted, v)) return -1;
    const int c = std::lexicographical_compare(have, have + 3, v, v + 3) ? -1 : std::equal(have, have + 3, v) ? 0 : 1;
    return least ? c >= 0 : c == 0;
}

static bool device(const std::string &name) {
    const std::string stem = lower(trim(name.substr(0, name.find('.'))));
    return stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
           (stem.size() == 4 && (startsWith(stem, "com") || startsWith(stem, "lpt")) && isdigit((unsigned char)stem[3]));
}
bool goodId(const std::string &id) {
    const size_t dot = id.find('.');
    if (id.size() > 64 || dot == std::string::npos) return false;
    for (auto &p : {id.substr(0, dot), id.substr(dot + 1)})
        if (p.empty() || p.front() == '-' || p.back() == '-' || p.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) return false;
    return !device(id);
}
std::string slug(const std::string &name) {
    std::string out;
    for (char c : lower(name)) {
        if (isalnum((unsigned char)c) && (unsigned char)c < 128) out += c;
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    out = out.substr(0, 40);
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? "my" : out;
}
std::string innerPath(const std::string &given) {
    std::string p = given;
    std::replace(p.begin(), p.end(), '\\', '/');
    while (!p.empty() && p.back() == '/') p.pop_back();
    if (p.empty() || p.size() > 400 || !isUtf8(p)) return "";
    for (auto &part : split(p, '/')) {
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ' || device(part)) return "";
        for (unsigned char c : part) if (c < 32 || c == 127 || std::string(":*?\"<>|").find(char(c)) != std::string::npos) return "";
    }
    return p;
}

bool ModSetting::accepts(const Json &v) const {
    auto within = [&] { return (min.is_null() || v.get<double>() >= min.get<double>()) && (max.is_null() || v.get<double>() <= max.get<double>()); };
    if (type == "bool") return v.is_boolean();
    if (type == "int") return v.is_number_integer() && within();
    if (type == "float") return v.is_number() && within();
    if (type == "string") return v.is_string();
    return type == "choice" && v.is_string() && std::find(choices.begin(), choices.end(), v.get<std::string>()) != choices.end();
}

Mod readManifest(const std::string &given) {
    const Json j = parseUntrusted(startsWith(given, "\xEF\xBB\xBF") ? given.substr(3) : given);
    if (!j.is_object()) throw Fail("its mod.json cannot be read");
    if (!j.contains("format") || !j["format"].is_number_integer() || j["format"] != 1) throw Fail("its mod.json has a format that Olive does not know");
    Mod m;
    m.id = str(j, "id"), m.name = str(j, "name"), m.version = str(j, "version"), m.author = str(j, "author");
    m.description = str(j, "description"), m.larp = str(j, "larp");
    int v[3] = {};
    if (!goodId(m.id)) throw Fail("its id has to be author.mod-name with a-z, 0-9 and -");
    if (trim(m.name).empty()) throw Fail("its mod.json has an empty name");
    if (!version(m.version, v)) throw Fail("its version has to be like 1.2.0");
    if (fits(m.larp, kLarp) < 0) throw Fail("its mod.json asks for an engine version that cannot be read");
    const Json needs = j.value("dependencies", Json::object()), settings = j.value("settings", Json::object());
    for (auto &[id, want] : needs.items()) {
        if (!goodId(id) || !want.is_string() || fits(want, kLarp) < 0) throw Fail("the mod it needs (" + id + ") cannot be read");
        m.needs[id] = want;
    }
    for (auto &i : j.value("incompatible", Json::array())) if (i.is_string()) m.incompatible.push_back(i);
    for (auto &[key, to] : {std::pair<const char *, std::string *>{"sky", &m.sky}, {"sounds", &m.sounds}, {"files", &m.files}, {"code", &m.code}}) {
        *to = str(j, key);
        if (to->empty()) continue;
        *to = innerPath(*to);
        if (to->empty()) throw Fail("a path in its mod.json leads out of the mod");
    }
    for (auto &[key, s] : settings.items()) {
        ModSetting x;
        if (!s.is_object()) throw Fail("its setting " + key + " cannot be read");
        x.key = key, x.name = str(s, "name"), x.about = str(s, "about"), x.type = str(s, "type");
        if (x.name.empty()) x.name = key;
        x.usual = s.value("default", Json());
        for (auto [name, to] : {std::pair<const char *, Json *>{"min", &x.min}, {"max", &x.max}}) if (s.contains(name) && s[name].is_number()) {
            if (std::fabs(s[name].get<double>()) > 1e9) throw Fail("its setting " + key + " has a limit that is too large");
            *to = s[name];
        }
        for (auto &c : s.value("choices", Json::array())) if (c.is_string() && !c.get<std::string>().empty()) x.choices.push_back(c);
        if (!x.accepts(x.usual)) throw Fail("its setting " + key + " does not accept its own default");
        m.settings.push_back(x);
    }
    return m;
}

const Mod *Packs::find(const std::string &id) const {
    for (auto &m : mods) if (m.id == id) return &m;
    return nullptr;
}
Packs scanPacks(const fs::path &packs) {
    Packs out;
    std::error_code ec;
    for (fs::directory_iterator it(packs, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = text(it->path().filename());
        if (startsWith(name, ".") || !it->is_directory(ec)) continue;
        try {
            Mod m = readManifest(readOrEmpty(it->path() / "mod.json", 1 << 20));
            if (m.id != name) throw Fail("the folder has to be called " + m.id);
            m.dir = it->path();
            out.mods.push_back(std::move(m));
        } catch (const std::exception &e) {
            out.broken.push_back({name, e.what()});
        }
    }
    std::sort(out.mods.begin(), out.mods.end(), [](auto &a, auto &b) { return a.id < b.id; });
    std::sort(out.broken.begin(), out.broken.end());
    return out;
}

// --- state.json --------------------------------------------------------------------------

static float number(const Json &j, const char *key, float usual, float min, float max) {
    if (!j.is_object() || !j.contains(key) || !j[key].is_number()) return usual;
    const double v = j[key];
    return v == v ? float(std::clamp(v, double(min), double(max))) : usual;
}
static bool colour(const Json &j, const char *key, Rgb &out) {
    if (!j.is_object() || !j.contains(key) || !j[key].is_array() || j[key].size() != 3) return false;
    Rgb c;
    for (size_t i = 0; i < 3; i++) {
        if (!j[key][i].is_number_integer() || j[key][i] < 0 || j[key][i] > 255) return false;
        c[i] = j[key][i];
    }
    out = c;
    return true;
}
static double tidy(float v) { return std::round(double(v) * 1000) / 1000; }

Json toJson(const Look &l) {
    Json g = {{"brightness", tidy(l.brightness)}, {"contrast", tidy(l.contrast)}, {"saturation", tidy(l.saturation)}, {"tint", l.tint},
              {"pointer", l.pointer.empty() ? Json() : Json(l.pointer)}, {"pointer_at", l.pointerAt}};
    for (const char *k : {"accent", "background", "text"}) g[std::string("menu_") + k] = l.menu.count(k) ? Json(l.menu.at(k)) : Json();
    return {{"sky_look", {{"turn", tidy(l.turn)}, {"brightness", tidy(l.skyBrightness)}, {"tint", l.skyTint}}}, {"game_look", g}};
}
Look lookFrom(const Json &j) {
    Look l;
    if (!j.is_object()) return l;
    const Json s = j.value("sky_look", Json()), g = j.value("game_look", Json());
    l.turn = number(s, "turn", 0, -360, 360), l.skyBrightness = number(s, "brightness", 1, 0, 4);
    colour(s, "tint", l.skyTint);
    l.brightness = number(g, "brightness", 1, 0.25f, 4), l.contrast = number(g, "contrast", 1, 0.25f, 4), l.saturation = number(g, "saturation", 1, 0, 4);
    colour(g, "tint", l.tint);
    l.pointer = str(g, "pointer");
    if (!l.pointer.empty()) l.pointer = innerPath(l.pointer);
    if (g.is_object() && g.contains("pointer_at") && g["pointer_at"].is_array() && g["pointer_at"].size() == 2)
        for (size_t i = 0; i < 2; i++) if (g["pointer_at"][i].is_number_integer()) l.pointerAt[i] = std::clamp(g["pointer_at"][i].get<int>(), 0, 255);
    for (const char *k : {"accent", "background", "text"}) {
        Rgb c;
        if (colour(g, (std::string("menu_") + k).c_str(), c)) l.menu[k] = c;
    }
    return l;
}

State::State(const fs::path &file) : file_(file), j_(Json::object()) {
    std::error_code ec;
    if (fs::exists(file, ec)) {
        std::string t;
        if (!readFile(file, t, 16 << 20)) throw Fail("Could not read " + text(file) + ".");
        j_ = Json::parse(t, nullptr, false);
        bool good = j_.is_object();
        for (const char *k : {"on", "order"})
            if (good && j_.contains(k)) {
                good = j_[k].is_array();
                for (auto &v : j_[k]) good = good && v.is_string();
            }
        for (const char *k : {"values", "autosave"}) if (good && j_.contains(k)) good = j_[k].is_object();
        if (!good) throw Fail(text(file) + " is damaged. Olive does not write over it: repair it, or move it away to begin anew.");
    }
    before_ = j_;
}
bool State::on(const std::string &id) const {
    const Json on = j_.value("on", Json::array());
    return std::find(on.begin(), on.end(), id) != on.end();
}
void State::turn(const std::string &id, bool want) {
    std::set<std::string> on = j_.value("on", std::set<std::string>());
    if (want == (on.count(id) > 0)) return;
    if (want) on.insert(id), j_["last_changed"] = id;
    else on.erase(id);
    j_["on"] = on;
    if (!want && sky() == id) j_["sky"] = nullptr;
    auto o = order();
    if (want && std::find(o.begin(), o.end(), id) == o.end()) o.push_back(id), j_["order"] = o;
}
std::vector<std::string> State::order() const { return j_.value("order", std::vector<std::string>()); }
void State::setOrder(const std::vector<std::string> &o) { if (o != order()) j_["order"] = o; }
std::string State::sky() const { return str(j_, "sky"); }
void State::setSky(const std::string &id) {
    if (!id.empty()) turn(id, true);
    if (id != sky()) j_["sky"] = id.empty() ? Json() : Json(id);
}
Json State::value(const Mod &m, const ModSetting &s) const {
    const Json all = j_.value("values", Json::object()).value(m.id, Json::object());
    return all.is_object() && all.contains(s.key) && s.accepts(all[s.key]) ? all[s.key] : s.usual;
}
void State::setValue(const Mod &m, const ModSetting &s, const Json &v) {
    if (!s.accepts(v) || v == value(m, s)) return;
    Json &all = j_["values"];
    if (!all.is_object()) all = Json::object();
    if (!all[m.id].is_object()) all[m.id] = Json::object();
    all[m.id][s.key] = v;
}
void State::forget(const std::string &id) {
    turn(id, false);
    auto o = order();
    o.erase(std::remove(o.begin(), o.end(), id), o.end());
    setOrder(o);
    if (j_.contains("values")) j_["values"].erase(id);
    if (str(j_, "last_changed") == id) j_["last_changed"] = nullptr;
}
void State::added(const std::string &id) { j_["last_changed"] = id; }
Look State::look() const { return lookFrom(j_); }
void State::setLook(const Look &l) {
    if (l == look()) return;
    const Json j = toJson(l);
    for (auto &[part, values] : j.items()) {
        if (!j_[part].is_object()) j_[part] = Json::object();
        for (auto &[k, v] : values.items()) j_[part][k] = v;
    }
}
bool State::flag(const char *name, bool usual) const { return j_.contains(name) && j_[name].is_boolean() ? j_[name].get<bool>() : usual; }
void State::setFlag(const char *name, bool on) { j_[name] = on; }
bool State::autosave() const {
    const Json a = j_.value("autosave", Json::object());
    return a.contains("on") && a["on"].is_boolean() && a["on"].get<bool>();
}
int State::autosaveMinutes() const {
    const Json a = j_.value("autosave", Json::object());
    return a.contains("minutes") && a["minutes"].is_number_integer() ? std::clamp(a["minutes"].get<int>(), 1, 240) : 10;
}
void State::setAutosave(bool on, int minutes) { j_["autosave"]["on"] = on, j_["autosave"]["minutes"] = std::clamp(minutes, 1, 240); }

static const char *const kChoices[] = {"on", "order", "values", "sky", "sky_look", "game_look"};
Json State::choices() const {
    Json out = Json::object();
    for (auto k : kChoices) if (j_.contains(k)) out[k] = j_[k];
    return out;
}
void State::setChoices(const Json &c) {
    Json next = j_;
    for (auto k : kChoices) {
        next.erase(k);
        if (c.is_object() && c.contains(k)) next[k] = c[k];
    }
    // Only what this class itself would accept from a file.
    auto words = [](const Json &v) { return v.is_array() && std::all_of(v.begin(), v.end(), [](const Json &s) { return s.is_string(); }); };
    for (auto k : {"on", "order"}) if (next.contains(k) && !words(next[k])) next.erase(k);
    if (next.contains("values") && !next["values"].is_object()) next.erase("values");
    if (next.contains("sky") && !next["sky"].is_string()) next["sky"] = nullptr;
    const Look l = lookFrom(next);
    next["sky_look"] = toJson(l)["sky_look"], next["game_look"] = toJson(l)["game_look"];
    j_ = next;
}
void State::save() {
    if (!changed()) return;
    writeWhole(file_, j_.dump(2) + "\n");
    before_ = j_;
}

// --- order -------------------------------------------------------------------------------

Resolved resolve(const std::vector<Mod> &mods, const State &state) {
    std::map<std::string, const Mod *> by;
    for (auto &m : mods) by[m.id] = &m;
    Resolved r;
    std::vector<std::string> wanted;
    auto want = [&](const std::string &id) { if (by.count(id) && state.on(id) && std::find(wanted.begin(), wanted.end(), id) == wanted.end()) wanted.push_back(id); };
    for (auto &id : state.order()) want(id);
    for (auto &m : mods) want(m.id);
    auto clash = [&](const std::string &a, const std::string &b) { auto &i = by[a]->incompatible; return std::find(i.begin(), i.end(), b) != i.end(); };
    for (auto &id : wanted) if (fits(by[id]->larp, kLarp) != 1) r.problems[id] = "needs engine version " + by[id]->larp + ", this is 1.4.3";
    for (size_t n = 0; n < wanted.size(); n++)
        for (size_t o = 0; o < n && !r.problems.count(wanted[n]); o++)
            if (!r.problems.count(wanted[o]) && (clash(wanted[n], wanted[o]) || clash(wanted[o], wanted[n])))
                r.problems[wanted[n]] = "does not work together with " + by[wanted[o]]->name;
    for (size_t before = r.problems.size() + 1; before != r.problems.size();) {
        before = r.problems.size();
        for (auto &id : wanted)
            for (auto &[dep, v] : by[id]->needs) {
                if (r.problems.count(id)) break;
                int have[3] = {};
                const Mod *d = by.count(dep) ? by[dep] : nullptr;
                if (d) version(d->version, have);
                if (!d) r.problems[id] = "needs " + dep + ", which is not installed";
                else if (fits(v, have) != 1) r.problems[id] = "needs " + d->name + " " + v + ", " + d->version + " is installed";
                else if (!state.on(dep)) r.problems[id] = "needs " + d->name + ", which is off";
                else if (r.problems.count(dep)) r.problems[id] = "needs " + d->name + ", which cannot be used";
            }
    }
    std::vector<std::string> left;
    for (auto &id : wanted) if (!r.problems.count(id)) left.push_back(id);
    while (!left.empty()) {
        auto ready = std::find_if(left.begin(), left.end(), [&](const std::string &id) {
            for (auto &d : by[id]->needs) if (std::find(r.order.begin(), r.order.end(), d.first) == r.order.end()) return false;
            return true;
        });
        if (ready == left.end()) {
            for (auto &id : left) r.problems[id] = "the mods it needs need each other in a circle";
            break;
        }
        r.order.push_back(*ready);
        left.erase(ready);
    }
    return r;
}

std::vector<std::pair<std::string, std::vector<std::string>>> conflicts(const std::vector<Mod> &mods, const std::vector<std::string> &order) {
    std::map<std::string, std::vector<std::string>> who;
    for (auto &id : order)
        for (auto &m : mods) {
            if (m.id != id) continue;
            std::set<std::string> touches;
            if (!m.sounds.empty()) for (auto &f : filesIn(m.dir / path8(m.sounds))) if (endsWith(f, ".wav")) touches.insert("sound " + f.substr(0, f.size() - 4));
            if (!m.files.empty()) for (auto &f : filesIn(m.dir / path8(m.files))) touches.insert("file " + lower(f));
            for (auto &t : touches) who[t].push_back(id);
        }
    std::vector<std::pair<std::string, std::vector<std::string>>> out;
    for (auto &w : who) if (w.second.size() > 1) out.push_back(w);
    return out;
}

// --- packages ----------------------------------------------------------------------------

struct Listing {
    Mod mod;
    uint64_t size = 0;
    std::vector<std::pair<Zip::Entry, std::string>> files;
};
static Listing list(const Zip &zip) {
    if (!zip.ok()) throw Fail("it is not a mod package");
    if (zip.entries().size() > 20000) throw Fail("it holds more than 20,000 files");
    Listing l;
    std::set<std::string> names;
    for (auto &e : zip.entries()) {
        if (e.link) throw Fail("it holds a link");
        const std::string path = innerPath(e.name);
        if (path.empty()) throw Fail("it holds a file with an unsafe name");
        if (e.name.back() == '/' || e.name.back() == '\\') continue;
        if (!names.insert(lower(path)).second) throw Fail("\"" + path + "\" is in it twice");
        l.size += e.size;
        l.files.push_back({e, path});
    }
    if (!names.count("mod.json") && !l.files.empty()) {
        // Packed with its folder around it, as file managers do.
        const std::string top = l.files[0].second.substr(0, l.files[0].second.find('/') + 1);
        if (!top.empty() && std::all_of(l.files.begin(), l.files.end(), [&](auto &f) { return startsWith(f.second, top); }))
            for (auto &f : l.files) f.second = f.second.substr(top.size());
    }
    for (auto &f : l.files)
        if (f.second == "mod.json") {
            std::string t;
            if (!zip.read(f.first, t, 1 << 20)) throw Fail("its mod.json cannot be read");
            l.mod = readManifest(t);
            return l;
        }
    throw Fail("there is no mod.json in it");
}

Mod inspectPack(const fs::path &package, uint64_t *size) {
    Listing l = list(Zip(package));
    if (size) *size = l.size;
    return l.mod;
}

// The mod goes in when it is whole, and the version before goes out with it.
static void swapIn(const fs::path &staged, const fs::path &packs, const std::string &id) {
    std::error_code ec;
    const fs::path place = packs / path8(id), old = hiddenName(packs, "old");
    const bool had = fs::exists(place, ec);
    if (had) {
        moved(place, old, ec);
        if (ec) throw Fail("the version before is in use: " + ec.message());
    }
    moved(staged, place, ec);
    if (ec) {
        std::error_code e;
        if (had) moved(old, place, e);
        throw Fail(ec.message());
    }
    fs::remove_all(old, ec);
}
struct Staged {
    fs::path dir;
    explicit Staged(const fs::path &packs) : dir(hiddenName(packs, "new")) {
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec) throw Fail("Could not write to " + text(packs) + ": " + ec.message() + ".");
    }
    ~Staged() { std::error_code ec; fs::remove_all(dir, ec); }
};

Mod installPack(const fs::path &package, const fs::path &packs) {
    const Zip zip(package);
    Listing l = list(zip);
    if (freeSpace(packs) < l.size + (50u << 20)) throw Fail("there is not enough free space: " + sizeText(l.size) + " are needed");
    Staged staged(packs);
    for (auto &[entry, path] : l.files) {
        std::string data;
        if (!zip.read(entry, data, 2000ull << 20)) throw Fail(path + " in it is damaged");
        writeWhole(staged.dir / path8(path), data);
    }
    swapIn(staged.dir, packs, l.mod.id);
    l.mod.dir = packs / path8(l.mod.id);
    return l.mod;
}
void createPack(const fs::path &packs, const Json &manifest, const std::vector<std::pair<std::string, std::string>> &files) {
    const std::string t = manifest.dump(2) + "\n";
    const Mod m = readManifest(t);
    Staged staged(packs);
    writeWhole(staged.dir / "mod.json", t);
    for (auto &[name, data] : files) {
        if (innerPath(name).empty()) throw Fail("\"" + name + "\" is not a safe file name");
        writeWhole(staged.dir / path8(innerPath(name)), data);
    }
    swapIn(staged.dir, packs, m.id);
}
void removePack(const fs::path &packs, const std::string &id) {
    if (!goodId(id) && innerPath(id) != id) throw Fail("That is not a mod.");
    if (id.find('/') != std::string::npos) throw Fail("That is not a mod.");
    std::error_code ec;
    const fs::path old = hiddenName(packs, "old");
    fs::rename(packs / path8(id), old, ec);
    if (ec && fs::exists(packs / path8(id))) throw Fail("The mod is in use: " + ec.message() + ".");
    fs::remove_all(old, ec);
}
void packFolder(const fs::path &folder, const fs::path &out) {
    readManifest(readOrEmpty(folder / "mod.json", 1 << 20));
    ZipOut zip(out);
    for (auto &f : filesIn(folder)) {
        if (startsWith(f, ".") || f.find("/.") != std::string::npos) continue;
        std::string data;
        if (!readFile(folder / path8(f), data, 2000ull << 20)) throw Fail("Could not read " + f + ".");
        zip.add(f, data);
    }
    zip.finish();
}
