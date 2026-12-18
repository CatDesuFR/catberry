#pragma once
#include <string>
#include <vector>

// A native "open files" dialog. kind "audio": several audio files; "cover": one image or mp4.
// Returns the chosen paths (empty if cancelled). Throws if no dialog can be shown.
std::vector<std::string> pickFiles(const std::string &kind);
