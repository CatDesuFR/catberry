// Named setups: everything the player chose, to go back to. And what two setups differ in.
#pragma once

#include "config.h"
#include "settings.h"

struct Setup {
    std::string name;
    Values settings;
    Json mods = Json::object();  // State::choices()
    bool seriesS = false, skipIntro = false;
    std::string theme;           // CSS; its files are in the slot's folder
    Layout layout;
};
inline constexpr size_t kMostSlots = 100;

struct Slot { std::string id; Setup setup; std::string when;  bool damaged = false; };
std::vector<Slot> slots(const Paths &p);
Setup currentSetup(const Config &c, const GameSettings &s, const State &st);
// Keeps it as `id`, or as a new one for "". The id.
std::string keepSlot(const Paths &p, const Setup &s, const Theme &theme, const std::string &id = "");
void renameSlot(const Paths &p, const std::string &id, const std::string &name);
std::string copySlot(const Paths &p, const std::string &id);
void deleteSlot(const Paths &p, const std::string &id);
// Puts the setup into use; nothing is saved yet. Mods that are gone are left out and named.
std::vector<std::string> useSlot(const Paths &p, const std::string &id, Config &c, GameSettings &s, State &st, const Packs &packs);

// Ready-made settings for a card: fastest, balanced, best.
struct Preset { const char *id, *name, *about; };
const std::vector<Preset> &presets();
Values presetValues(const std::string &id, const Card &card);
