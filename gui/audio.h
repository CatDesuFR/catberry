// The creator's song: one file, looping, while the Creators tab is open.
#pragma once

#include <string>

// Starts `file` looping (keeps playing if it already is). False if it
// couldn't be played (no sound device, unreadable file).
bool songPlay(const std::string &file);
void songStop();
void songSetMuted(bool muted);
bool songMuted();
// Frees the sound device (when the window closes).
void songShutdown();
