// Reading files, and changing them safely: whole or not at all, with a backup
// of the original before Chablis's first change.
#pragma once

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

bool readFile(const fs::path &file, std::string &out, size_t limit = 256u << 20);
// Writes a temporary file next to `file`, then renames it into place.
bool writeFile(const fs::path &file, const std::string &content);
// Removes a regular file. A missing file also counts as success.
bool removeRegularFile(const fs::path &file);
// Copies `file` to `folder` unless a backup is already there. True when a
// backup exists afterwards, or there is nothing to back up.
bool backupOnce(const fs::path &file, const fs::path &folder);
