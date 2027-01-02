// Mods: what is installed, what is on, in which order, and why one is left out. The same
// rules as in the engine, which has the last word.
#pragma once

#include "json.hpp"
#include "paths.h"

#include <array>
#include <map>

using Json = nlohmann::json;
using Rgb = std::array<int, 3>;

struct ModSetting {
    std::string key, name, about, type;  // bool, int, float, string, choice
    Json usual, min, max;
    std::vector<std::string> choices;
    bool accepts(const Json &value) const;
};
struct Mod {
    std::string id, name, version, author, description, larp;
    std::map<std::string, std::string> needs;
    std::vector<std::string> incompatible;
    std::vector<ModSetting> settings;
    std::string sky, sounds, files, code;  // folders and the library in it, "" for none
    fs::path dir;
};

bool goodId(const std::string &id);
// A name as an id can have it: "My Sky!" -> "my-sky".
std::string slug(const std::string &name);
std::string innerPath(const std::string &path);  // "" when it is not safe
Mod readManifest(const std::string &text);       // throws Fail

struct Packs {
    std::vector<Mod> mods;
    std::vector<std::pair<std::string, std::string>> broken;  // folder and reason
    const Mod *find(const std::string &id) const;
};
Packs scanPacks(const fs::path &packs);

struct Look {  // how the game's sky and picture look
    float turn = 0, skyBrightness = 1;
    Rgb skyTint{255, 255, 255};
    float brightness = 1, contrast = 1, saturation = 1;
    Rgb tint{255, 255, 255};
    std::string pointer;
    std::array<int, 2> pointerAt{0, 0};
    std::map<std::string, Rgb> menu;  // accent, background, text; missing: as the game has it
    bool operator==(const Look &o) const {
        return std::tie(turn, skyBrightness, skyTint, brightness, contrast, saturation, tint, pointer, pointerAt, menu) ==
               std::tie(o.turn, o.skyBrightness, o.skyTint, o.brightness, o.contrast, o.saturation, o.tint, o.pointer, o.pointerAt, o.menu);
    }
};
Json toJson(const Look &l);
Look lookFrom(const Json &j);  // wrong parts are left at their usual value

// mods/state.json. What Olive does not know in it is kept.
class State {
public:
    explicit State(const fs::path &file);  // throws Fail when it is damaged; it is never written over then
    bool on(const std::string &id) const;
    void turn(const std::string &id, bool on);
    std::vector<std::string> order() const;
    void setOrder(const std::vector<std::string> &order);
    std::string sky() const;
    void setSky(const std::string &id);  // also switches it on; "" for the game's own
    Json value(const Mod &m, const ModSetting &s) const;
    void setValue(const Mod &m, const ModSetting &s, const Json &value);
    void forget(const std::string &id);
    void added(const std::string &id);
    Look look() const;
    void setLook(const Look &l);
    bool flag(const char *name, bool usual) const;  // save_copies, find_sounds, allow_inject
    void setFlag(const char *name, bool on);
    bool autosave() const;
    int autosaveMinutes() const;
    void setAutosave(bool on, int minutes);
    // The part a slot keeps and brings back: on, order, values, sky and looks.
    Json choices() const;
    void setChoices(const Json &choices);
    bool changed() const { return j_ != before_; }
    void save();

private:
    fs::path file_;
    Json j_, before_;
};

struct Resolved {
    std::vector<std::string> order;
    std::map<std::string, std::string> problems;
};
Resolved resolve(const std::vector<Mod> &mods, const State &state);
// "file x.ytd" -> the mods that change it, the one that wins last.
std::vector<std::pair<std::string, std::vector<std::string>>> conflicts(const std::vector<Mod> &mods, const std::vector<std::string> &order);

Mod inspectPack(const fs::path &package, uint64_t *size = nullptr);
Mod installPack(const fs::path &package, const fs::path &packs);
void createPack(const fs::path &packs, const Json &manifest, const std::vector<std::pair<std::string, std::string>> &files);
void removePack(const fs::path &packs, const std::string &id);
void packFolder(const fs::path &folder, const fs::path &out);
