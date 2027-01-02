#include "share.h"

#include "base64.h"
#include "picture.h"
#include "safejson.h"
#include "sha256.h"
#include "sound.h"
#include "zip.h"

#include <algorithm>

static constexpr size_t kMostText = 200000;
static constexpr uint64_t kMostSound = 400u << 20;  // of all sounds in a file together, unpacked
static constexpr const char *kPrefix = "olive:";

static bool isControl(const std::string &key) {
    if (startsWith(key, "key:")) return true;
    const Option *o = settingsList().find(key);
    return o && o->tab == "Controls";
}
// These belong to the PC and not to taste.
static bool ofThisPc(const std::string &key) { return key == "resolution" || key == "small_card" || key == "stream_budget" || key == "card_budget" || key == "language" || key == "game_language" || key == "display_mode" || key == "advisor"; }

static Json build(const Setup &s, const ShareParts &parts) {
    Json j = {{"olive", 1}};
    if (!s.name.empty()) j["name"] = s.name;
    Json set = Json::object();
    for (auto &[k, v] : s.settings) if (!ofThisPc(k) && (isControl(k) ? parts.controls : parts.graphics)) set[k] = v;
    if (!set.empty()) j["settings"] = set;
    if (parts.ingame) {
        Look l = lookFrom(s.mods);
        l.pointer.clear();  // the picture only goes into a file
        j["look"] = toJson(l);
    }
    if (parts.look && !s.theme.empty()) {
        Theme t = readTheme(s.theme, {});
        t.picture.clear(), t.font.clear();
        j["theme"] = writeTheme(t, "Shared"), j["layout"] = toJson(s.layout);
    }
    return j;
}

std::string shareText(const Setup &s, const ShareParts &parts) { return kPrefix + toBase64(build(s, parts).dump()); }

void shareFile(const fs::path &file, const Setup &s, const Theme &theme, const Paths &p, const Packs &packs, const ShareParts &parts) {
    Json j = build(s, parts);
    ZipOut zip(file);
    std::string data;
    if (parts.look && !theme.picture.empty() && readFile(path8(theme.picture), data, 60u << 20)) {
        zip.add("background.png", png(smaller(decodePicture(data, "The background"), 3840)));
        Theme t = theme;
        t.picture = "background.png", t.font.clear();
        j["theme"] = writeTheme(t, "Shared");
    }
    const Look l = lookFrom(s.mods);
    if (parts.ingame && !l.pointer.empty() && readFile(p.mods() / path8(l.pointer), data, 4u << 20)) {
        zip.add("pointer.png", png(decodePicture(data, "The pointer")));
        j["look"] = toJson(l), j["look"]["game_look"]["pointer"] = "pointer.png";
    }
    const std::string sky = s.mods.contains("sky") && s.mods["sky"].is_string() ? s.mods["sky"].get<std::string>() : "";
    const Mod *m = packs.find(sky);
    if (parts.sky && m && !m->sky.empty()) {
        for (auto &[name, face] : loadSky(m->dir / path8(m->sky)).files()) zip.add(name, face);
        j["sky"] = m->name;
    }
    if (parts.sounds) {
        uint64_t soundBytes = 0;
        Json names = Json::array();
        const Json on = s.mods.value("on", Json::array());
        for (auto &mod : packs.mods) {
            // Only the player's own sounds: a pack of someone else is theirs to give away.
            if (mod.sounds.empty() || !startsWith(mod.id, "my.") || std::find(on.begin(), on.end(), mod.id) == on.end()) continue;
            for (auto &f : filesIn(mod.dir / path8(mod.sounds)))
                if (endsWith(f, ".wav") && readFile(mod.dir / path8(mod.sounds) / path8(f), data, 200u << 20)) {
                    const std::string id = f.substr(0, f.size() - 4);
                    if (std::find(names.begin(), names.end(), id) != names.end()) continue;
                    if ((soundBytes += data.size()) > kMostSound) throw Fail("Your sounds are too large to share together. Leave them out.");
                    zip.add("sounds/" + f, data), names.push_back(id);
                }
        }
        if (!names.empty()) j["sounds"] = names;
    }
    zip.add("preset.json", j.dump(1));
    zip.finish();
}

static std::string shown(const Option &o, const std::string &value) {
    if (value.empty()) return "as in the game";
    for (auto &v : o.values) if (v.first == value) return v.second;
    return value;
}
static std::string keyLabel(const std::string &key) {
    if (key == "key:profile") return "Controller keys: layout";
    for (auto &b : settingsList().binds) {
        for (auto &a : b.actions) if ("key:" + a.key == key) return b.scene + ": " + b.label;
        if ("key:" + b.axis.key == key) return b.scene + ": " + b.section;
    }
    for (auto &k : settingsList().pad) if ("key:" + k.key == key) return "Controller: " + k.label;
    return "";
}

Incoming readShared(const std::string &given, const fs::path &file, const Setup &now, const Config &c) {
    Incoming in;
    std::string data;
    if (!file.empty()) {
        in.file = file;
        const Zip zip(file);
        if (!zip.ok() || !zip.read("preset.json", data, 1u << 20)) throw Fail("That is not a preset of Olive.");
    } else {
        std::string t;
        for (char ch : given) if (!isspace((unsigned char)ch)) t += ch;
        if (!startsWith(t, kPrefix)) throw Fail("A shared setup begins with \"olive:\". Copy all of it.");
        if (t.size() > kMostText) throw Fail("That text is too long to be a setup of Olive.");
        if (!fromBase64(t.substr(6), data)) throw Fail("That text is damaged or not complete.");
    }
    const Json j = parseUntrusted(data);
    if (!j.is_object() || !j.contains("olive") || !j["olive"].is_number_integer()) throw Fail("That text is damaged or not complete.");
    if (j["olive"] != 1) throw Fail("That setup was made by a newer Olive.");
    if (!isUtf8(data)) throw Fail("That text is damaged or not complete.");
    in.data = {{"settings", Json::object()}};
    if (j.contains("name") && j["name"].is_string()) in.name = cut(j["name"].get<std::string>(), 80);
    if (!isUtf8(in.name)) in.name.clear();
    if (j.contains("settings") && j["settings"].is_object())
        for (auto &[k, v] : j["settings"].items()) {
            if (!v.is_string() || in.changes.size() > 600 || ofThisPc(k)) continue;
            const std::string value = v;
            const Option *o = settingsList().find(k);
            const std::string before = now.settings.count(k) ? now.settings.at(k) : "";
            if (value == before) continue;
            if (o) {
                if (std::none_of(o->values.begin(), o->values.end(), [&](auto &x) { return x.first == value; })) continue;
                in.changes.push_back({k, o->tab, o->label, shown(*o, before), shown(*o, value)});
            } else {
                const std::string label = keyLabel(k);
                if (label.empty() || value.size() > 120 || value.find_first_of("\r\n;#=") != std::string::npos) continue;
                in.changes.push_back({k, "Keys", label, before.empty() ? "usual" : before, value});
            }
            in.data["settings"][k] = value;
        }
    if (j.contains("look") && j["look"].is_object()) {
        Look l = lookFrom(j["look"]), have = lookFrom(now.mods);
        // A pointer counts only when its picture is in the file.
        const bool pointer = l.pointer == "pointer.png" && !file.empty() && Zip(file).find("pointer.png");
        l.pointer.clear();
        const Json a = toJson(l), b = toJson(have);
        for (auto [part, label] : {std::pair<const char *, const char *>{"sky_look", "How the sky is turned and coloured"}, {"game_look", "Picture and F10 menu colours"}}) {
            Json x = a[part], y = b[part];
            for (const char *k : {"pointer", "pointer_at"}) x.erase(k), y.erase(k);
            if (x != y) in.changes.push_back({part, "In-game", label, "yours", "theirs"}), in.data[part] = x;
        }
        if (pointer) in.changes.push_back({"pointer", "In-game", "Mouse pointer", have.pointer.empty() ? "the game's" : "yours", "theirs"}), in.data["pointer_at"] = l.pointerAt;
    }
    if (j.contains("theme") && j["theme"].is_string() && j["theme"].get<std::string>().size() < 20000) {
        Theme t = readTheme(j["theme"], {});
        Theme have = c.theme;
        have.picture.clear(), have.font.clear();
        const bool picture = !file.empty() && Zip(file).find("background.png");
        if (!(t == have) || picture) in.changes.push_back({"theme", "Launcher", picture ? "Colours and background picture" : "Colours and sizes", "yours", "theirs"}), in.data["theme"] = j["theme"];
        const Layout l = layoutFrom(j.value("layout", Json()));
        if (!(l == c.layout)) in.changes.push_back({"layout", "Launcher", "Where the pages are", "yours", "theirs"}), in.data["layout"] = toJson(l);
    }
    if (!file.empty()) {
        const Zip zip(file);
        if (zip.find("sky/front.png")) {
            std::string n = j.contains("sky") && j["sky"].is_string() ? cut(j["sky"].get<std::string>(), 60) : "";
            if (n.empty() || !isUtf8(n)) n = "Shared sky";
            in.changes.push_back({"sky", "Sky", n, "yours", "theirs"}), in.data["sky"] = n;
        }
        int sounds = 0, channels, rate;
        for (auto &e : zip.entries()) if (startsWith(e.name, "sounds/") && endsWith(e.name, ".wav") && soundId(e.name.substr(7, e.name.size() - 11), channels, rate)) sounds++;
        if (sounds) in.changes.push_back({"sounds", "Sounds", std::to_string(sounds) + (sounds == 1 ? " sound" : " sounds"), "-", "added"});
    }
    return in;
}

static std::string mark(const std::vector<std::pair<std::string, std::string>> &files) {
    std::string all;
    for (auto &[name, data] : files) all += name + sha256Hex(data);
    return sha256Hex(all).substr(0, 8);
}

void takeShared(const Incoming &in, const Paths &p, Config &c, GameSettings &s, State &st) {
    auto take = [&](const std::string &id) { return std::any_of(in.changes.begin(), in.changes.end(), [&](auto &x) { return x.id == id && x.take; }); };
    // First what can fail: reading the pictures and sounds of the file.
    Theme theme = c.theme;
    Look look = st.look();
    std::string data, sky, sounds;
    std::vector<std::pair<std::string, std::string>> files;
    if (!in.file.empty()) {
        const Zip zip(in.file);
        if (take("theme")) {
            theme = readTheme(in.data["theme"], {});
            if (zip.read("background.png", data, 100u << 20)) {
                // Everything gets a name of its own: what an earlier preset brought may be in a slot.
                const std::string made = png(smaller(decodePicture(data, "The background"), 3840));
                const fs::path to = p.own / "look" / ("background-" + sha256Hex(made).substr(0, 12) + ".png");
                writeWhole(to, made);
                theme.picture = text(to);
            }
        }
        if (take("pointer")) {
            if (!zip.read("pointer.png", data, 8u << 20)) throw Fail("The pointer in it is damaged.");
            const std::string made = png(smaller(decodePicture(data, "The pointer"), 256));
            look.pointer = "pointer-" + sha256Hex(made).substr(0, 12) + ".png";
            writeWhole(p.mods() / path8(look.pointer), made);
            for (size_t i = 0; i < 2; i++) look.pointerAt[i] = in.data["pointer_at"][i];
        }
        if (take("sky")) {
            Cube cube;
            for (int f = 0; f < 6; f++) {
                if (!zip.read(std::string("sky/") + Cube::name(f) + ".png", data, 100u << 20)) throw Fail("The sky in it is damaged.");
                Picture one = decodePicture(data, "The sky");
                if (one.w != one.h || one.w > 4096 || (f && one.w != cube.faces[0].w)) throw Fail("The sky in it is damaged.");
                cube.faces[size_t(f)] = resized(one, std::clamp(one.w, 64, 2048), std::clamp(one.w, 64, 2048));
            }
            const std::string name = in.data["sky"];
            files = cube.files();
            sky = "shared." + slug(name) + "-" + mark(files);
            createPack(p.packs(), {{"format", 1}, {"id", sky}, {"name", name}, {"version", "1.0.0"}, {"author", "Shared"}, {"description", "From a shared preset"}, {"sky", "sky"}}, files);
            files.clear();
        }
        if (take("sounds")) {
            uint64_t all = 0;
            for (auto &e : zip.entries()) {
                int channels, rate;
                if (!startsWith(e.name, "sounds/") || !endsWith(e.name, ".wav") || !soundId(e.name.substr(7, e.name.size() - 11), channels, rate)) continue;
                if (e.size > kMostSound || !zip.read(e, data, 200u << 20)) throw Fail("The sounds in it are damaged or too large.");
                const fs::path temp = p.own / "downloads" / "shared.wav";
                writeWhole(temp, data);
                std::error_code ec;
                try {
                    files.push_back({e.name, wav(converted(readSound(temp), channels, rate))});
                } catch (...) { fs::remove(temp, ec); throw; }
                fs::remove(temp, ec);
                // Counted as they are unpacked: a small file can hold a very long sound.
                if ((all += files.back().second.size()) > kMostSound) throw Fail("The sounds in it are too large.");
            }
            sounds = "shared.sounds-" + mark(files);
            createPack(p.packs(), {{"format", 1}, {"id", sounds}, {"name", "Shared sounds"}, {"version", "1.0.0"}, {"author", "Shared"}, {"sounds", "sounds"}}, files);
        }
    } else if (take("theme")) theme = readTheme(in.data["theme"], {});
    Values values = s.all();
    for (auto &[k, v] : in.data["settings"].items()) if (take(k)) values[k] = v;
    s.put(values, false, true);
    if (take("sky_look")) { const Look l = lookFrom({{"sky_look", in.data["sky_look"]}}); look.turn = l.turn, look.skyBrightness = l.skyBrightness, look.skyTint = l.skyTint; }
    if (take("game_look")) {
        const Look l = lookFrom({{"game_look", in.data["game_look"]}});
        look.brightness = l.brightness, look.contrast = l.contrast, look.saturation = l.saturation, look.tint = l.tint, look.menu = l.menu;
    }
    st.setLook(look);
    if (!sky.empty()) st.setSky(sky);
    if (!sounds.empty()) st.turn(sounds, true);
    c.theme = theme;
    if (take("layout")) c.layout = layoutFrom(in.data["layout"]);
}
