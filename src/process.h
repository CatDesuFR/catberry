// Running other programs (curl, the package manager, the tools).
#pragma once

#include <string>
#include <vector>

// Runs a program with this terminal, waits, returns its exit code
// (127 when it cannot be started).
int runProgram(const std::vector<std::string> &argv);
// Runs a program and collects what it prints; true when it exits with 0.
bool captureOutput(const std::vector<std::string> &argv, std::string &out);
// Runs a program, throwing away what it prints; true when it exits with 0.
bool captureOutputQuiet(const std::vector<std::string> &argv);
bool isRoot();
// The command prefixed with sudo, unless already root (Linux); unchanged on Windows.
// Run from the window (CATBERRY_GUI=1, no terminal for a password): pkexec,
// which asks with a system dialog.
std::vector<std::string> withSudo(std::vector<std::string> argv);
// Opens the catberry window (catberry-gui, next to this program or on PATH)
// and returns without waiting; false if it couldn't be started.
bool startGui();
