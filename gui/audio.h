// Plays one preview at a time.
#pragma once

#include <string>

// Plays `file` from the start. False if it
// couldn't be played (no sound device, unreadable file).
bool songPlay(const std::string &file);
void songStop();
void songStop(const std::string &file);
// Validates a short sound without opening a playback device.
bool soundDecodes(const std::string &bytes, const std::string &extension, std::string &error);
void songSetMuted(bool muted);
bool songMuted();
// Frees the sound device (when the window closes).
void songShutdown();
