// Starting the game.
#pragma once

#include "game.h"
#include "paths.h"
#include "process.h"

struct HowToStart {
    bool seriesS = false;     // as the smaller console: less memory
    bool skipIntro = false;
    std::vector<std::string> more;  // typed by the player, for the engine
};
Start gameStart(const Paths &p, const Game &g, const HowToStart &how);
// Is it running, also when another Olive started it?
bool gameRunning();
// What the log says about how it ended; "" when it ended well.
std::string whyEnded(const Paths &p, int code);
// The last lines of the log.
std::string logTail(const Paths &p, size_t bytes = 24000);
