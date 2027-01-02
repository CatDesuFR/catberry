// Giving a setup to someone else: as text that begins with "olive:", or as a file that can
// also hold a sky, sounds and pictures. Never in it: folders, saves, names, mod code.
// What comes in is from strangers: sizes are limited, every picture and sound is read and
// written anew, and nothing counts before the player says so.
#pragma once

#include "slots.h"

struct ShareParts {
    bool graphics = true, controls = true, ingame = true, look = true;
    bool sky = false, sounds = false;  // only in a file
};
std::string shareText(const Setup &s, const ShareParts &parts);
void shareFile(const fs::path &file, const Setup &s, const Theme &theme, const Paths &p, const Packs &packs, const ShareParts &parts);

struct Change {
    std::string id, group, what, before, after;
    bool take = true;
};
struct Incoming {
    Json data;        // as it came, checked
    fs::path file;    // the .olive-preset, when it was one
    std::string name;
    std::vector<Change> changes;  // against what is set now
};
Incoming readShared(const std::string &textOrEmpty, const fs::path &file, const Setup &now, const Config &c);
// Puts the ticked changes into use; not saved yet. What was made on the disk: own packs
// for a sky and sounds.
void takeShared(const Incoming &in, const Paths &p, Config &c, GameSettings &s, State &st);
