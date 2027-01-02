// Running other programs: curl, Proton, the game.
#pragma once

#include "files.h"

#include <map>
#include <memory>

struct Start {
    std::vector<std::string> argv;               // UTF-8; the first is the program
    fs::path in;                                 // its working folder, empty: this one
    std::map<std::string, std::string> set;      // environment to add
    std::vector<std::string> unsetPrefixes;      // variables that begin so are left out
    fs::path log;                                // what it writes goes here, over the old file
    bool pipe = false;                           // or can be read with Child::read
};

// A program that runs. It goes on when this object goes away.
class Child {
public:
    explicit Child(const Start &start);          // throws Fail when it cannot be started
    ~Child();
    Child(const Child &) = delete;
    Child &operator=(const Child &) = delete;
    bool running();
    int exitCode();                              // waits
    bool read(std::string &more);                // what it has written since; does not wait
    void stop();                                 // with everything it started; waits

private:
    struct Inside;
    std::unique_ptr<Inside> in_;
};

// Runs to the end and gives what it wrote; true when it ended with 0.
bool capture(const Start &start, std::string &out);
// Runs and passes on each line until it ends or `stopped`. Throws Fail with its last line.
void runToEnd(const Start &start, const std::function<void(const std::string &)> &line, const std::function<bool()> &stopped);
bool onPath(const std::string &program);
// Opens a file or folder in the system's own program.
void openOutside(const fs::path &what);
// A file or folder chosen in the system's dialog; empty when it was closed.
enum class Pick { File, Files, Folder, Save };
std::vector<fs::path> choose(Pick what, const std::string &title, const std::string &kind, const std::vector<std::string> &endings,
                             const std::string &name = "");
