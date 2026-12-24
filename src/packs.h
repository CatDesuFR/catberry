// Community packs: Fleasion's public gallery. A pack is a list of rules that
// swap a game's assets. Everything in it is untrusted.
#pragma once

#include "paths.h"

#include <functional>
#include <vector>

struct Pack {
    std::string id, title, game, creator, about, source, config, license;
    std::vector<std::string> kinds;
    bool builtIn = false;  // one of Fleasion's own presets
};

struct Rule {
    std::string name, mode, url;
    int face = -1;         // which sky face it replaces, or -1
    bool ticked = true;
    std::string raw;       // the rule as Fleasion wrote it
};

// Downloads `url` (HTTPS only, at most `limit` bytes). Tests replace it.
extern std::function<bool(const std::string &url, const fs::path &file, size_t limit)> packFetch;

bool safeUrl(const std::string &url);
bool isImage(const std::string &bytes);
bool isAudio(const std::string &bytes);

// The gallery, from a copy that is at most a day old. Without internet: the
// last copy, and `note` says so. False when there is none.
bool listPacks(const Paths &paths, std::vector<Pack> &packs, std::string &note);
bool parsePack(const std::string &json, Pack &pack);

bool fetchRules(const Pack &pack, std::vector<Rule> &rules, std::vector<std::string> &notes, std::string &error);
bool readRules(const std::string &json, std::vector<Rule> &rules, std::vector<std::string> &notes, std::string &error);
// Whether the ticked rules hold all six sky faces as pictures.
bool hasSky(const std::vector<Rule> &rules);
// Downloads those six and returns the sky for Settings::sky ("" on failure).
std::string savePackSky(const Paths &paths, const Pack &pack, const std::vector<Rule> &rules, std::string &error);
// Writes the ticked rules as a Fleasion config.
bool exportForFleasion(const std::vector<Rule> &rules, const fs::path &out, std::string &error);
