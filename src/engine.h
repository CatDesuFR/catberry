// Installing and updating the edited engine, and the libraries of the card makers.
#pragma once

#include "game.h"
#include "net.h"
#include "paths.h"

// The version in the engine's folder: "1.0.0", "" for none, "other" for one that Olive 1.0
// did not put there (an older Olive, LarpCity), "damaged" when an install was cut short.
std::string engineVersion(const Paths &p);
bool engineReady(const Paths &p);
Remote engineFile();
// Downloads and installs it into p.engine. Settings, keys, mods and saves there are kept.
void installEngine(const Paths &p, const Report &report);
void installEngineFrom(const Paths &p, const fs::path &zip, const Report &report);
// Checks every file of it. Returns those that are wrong.
std::vector<std::string> checkEngine(const Paths &p, const Report &report);

struct MakerFiles {
    const char *id, *maker, *what, *licence;  // licence: assets/licences/<licence>
    std::vector<std::pair<Remote, std::string>> files;  // and where each goes in the engine
};
const std::vector<MakerFiles> &makerFiles();
// Those that are damaged; they are taken away, so that Install gets them again.
std::vector<std::string> checkMakerFiles(const Paths &p, const Report &report);
bool has(const Paths &p, const MakerFiles &m);
uint64_t size(const MakerFiles &m);
// Which of them this PC wants.
bool wanted(const MakerFiles &m, const Card &card);
void install(const Paths &p, const MakerFiles &m, const Report &report);
void remove(const Paths &p, const MakerFiles &m);
std::string licenceText(const std::string &name);
