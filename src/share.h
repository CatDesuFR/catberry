// "chablis:1:..." strings: settings to pass to a friend. No pictures, no paths,
// nothing about the account. A string from someone else is untrusted.
#pragma once

#include "settings.h"

struct Change {
    std::string key;            // "fps", "sky", "theme", "closeOnLeave" or "flag:<name>"
    std::string before, after;  // "" = not set
    bool ticked = true;
};

constexpr size_t kMaxString = 64 * 1024;

std::string exportString(const Settings &settings);
// Lists what the string would change. `notes` says what was left out and why.
// False, with `error` and no changes, when the string can't be used at all.
bool readString(const std::string &text, const Settings &now, std::vector<Change> &changes,
                std::vector<std::string> &notes, std::string &error);
Settings applyTicked(Settings settings, const std::vector<Change> &changes);
// Things that work against each other (a grey sky flag and a custom sky).
std::vector<std::string> conflicts(const Settings &settings);
