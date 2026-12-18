#pragma once
// Starting and stopping Spotify, and small process helpers.
#include "spotify_find.h"

#include <string>
#include <vector>

// Starts argv[0] with the rest as arguments, detached from us; false if it couldn't start.
bool spawnDetached(const std::vector<std::string> &argv);
// Runs argv and waits; returns the exit code (-1 if it couldn't start). Output goes to `out` when given.
int runAndWait(const std::vector<std::string> &argv, std::string *out = nullptr);
bool spotifyRunning(const Spotify &s);
// Closes Spotify and waits up to timeoutMs for it to be gone.
bool closeSpotify(const Spotify &s, int timeoutMs);
int currentPid();
bool pidAlive(int pid);
std::string selfExePath();
