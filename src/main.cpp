// catberry-chablis: launch Roblox with your own look and settings.
#include "../gui/app.h"
#include "cli.h"

#include <cstdlib>
#include <iostream>

int main(int argc, char **argv) {
    const char *home = std::getenv("HOME");
    if (!home || !*home) {
        std::cerr << "Chablis can't find your home folder.\n";
        return 1;
    }
    int code = runCommand(findPaths(home), {argv + 1, argv + argc}, std::cin, std::cout, std::cerr, runWindow);
    std::cout.flush();
    std::_Exit(code);  // don't wait for a file picker or a download the closed window had open
}
