// What Olive remembers of its own: the game's folder, how it starts, how the window looks.
#pragma once

#include "launch.h"
#include "packs.h"
#include "theme.h"

struct Layout {
    std::string side = "left";          // left, right or top
    std::vector<std::string> order;     // page ids; those missing follow in their usual order
    std::vector<std::string> hidden;
    bool operator==(const Layout &o) const { return side == o.side && order == o.order && hidden == o.hidden; }
};
Json toJson(const Layout &l);
Layout layoutFrom(const Json &j);

struct Config {
    std::string game;                   // folder
    HowToStart start;
    std::string moreText;               // start.more as typed
    Theme theme;
    Layout layout;
    std::string slot;                   // the one used last
    bool licencesSeen = false;
    bool minimise = true;               // while the game runs
    int width = 1180, height = 760;
    std::string note;                   // what could not be read; not kept
};
// The first time, what the launcher of Olive 0.3 remembered is taken over.
Config loadConfig(const Paths &p);
// As it was written: a picture or font from elsewhere is a copy of Olive's own then.
Config saveConfig(const Paths &p, const Config &c);
// "-a 'b c'" -> two words. Throws Fail for an open quote.
std::vector<std::string> words(const std::string &line);
