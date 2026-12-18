#pragma once
#include <string>
#include <vector>

// A native "open files" dialog. kind "audio": several audio files; "cover": one image or mp4.
// Returns the chosen paths (empty if cancelled). Throws if no dialog can be shown.
std::vector<std::string> pickFiles(const std::string &kind);

// Shows a message to someone who opened Spotify from a shortcut (no terminal).
// Best effort: prints to stderr when no dialog can be shown.
void showMessage(const std::string &title, const std::string &text);
