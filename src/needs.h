// What the game needs on Linux besides the engine: umu-launcher, a Proton and its Wine
// folder. Windows needs none of it.
#pragma once

#include "net.h"
#include "paths.h"

struct Needs {
    bool umu = false, prefix = false;
    std::string proton;                 // the one that is used
    std::vector<std::string> programs;  // of the distribution, missing; the game starts without them
    bool ready() const { return umu && !proton.empty() && prefix; }
    uint64_t downloads() const;
};
// From what the engine's own start script says.
Needs readNeeds(const std::string &said);
Needs checkNeeds(const Paths &p);
// Installs what is missing. Returns a note about what the game can do without.
std::string installNeeds(const Paths &p, const Needs &needs, const Report &report);
