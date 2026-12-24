// The commands of catberry-chablis.
#pragma once

#include "paths.h"

#include <istream>
#include <ostream>
#include <vector>

// `window` opens the window. Returns the exit code.
int runCommand(const Paths &paths, const std::vector<std::string> &args, std::istream &in, std::ostream &out,
               std::ostream &err, int (*window)());
