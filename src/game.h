// The player's own copy of the game, and the graphics card.
#pragma once

#include "files.h"

struct Game {
    fs::path dir, exe;
    std::string title, version;
    std::string id;  // the folder in `data` the engine keeps its files in
};

// Throws Fail with what is missing.
Game readGame(const fs::path &dir);
// Games in the usual places.
std::vector<Game> findGames();
std::vector<Game> findGamesUnder(const std::vector<fs::path> &roots);

enum class Maker { Unknown, Nvidia, Amd, Intel };
struct Card {
    Maker maker = Maker::Unknown;
    std::string name;
    int memoryMb = 0;  // 0: not known
};
Card findCard();
std::string makerName(Maker m);
