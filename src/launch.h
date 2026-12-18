#pragma once
#include <string>
#include <vector>

// Starts Spotify with the add-on and serves it until Spotify closes.
int runLaunch(const std::vector<std::string> &args);
// Starts Spotify, checks injection and the helper round trip, then closes it again.
int runProbe();
