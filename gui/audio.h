// Plays one sound at a time (the starter sounds' play buttons).
#pragma once

#include <string>

// Plays `file` from the start. False if it
// couldn't be played (no sound device, unreadable file).
bool songPlay(const std::string &file);
void songStop();
void songSetMuted(bool muted);
bool songMuted();
// Frees the sound device (when the window closes).
void songShutdown();
