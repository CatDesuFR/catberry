#include "flagsets.h"
#include "files.h"
#include "safejson.h"

#include <algorithm>
#include <sstream>

using nlohmann::json;

namespace {
const size_t kMostFlags = 500, kMostSets = 100;

fs::path fileOf(const Paths &p) { return p.data / "flag-sets.json"; }

// "True" and "False" are how some launchers write switches.
std::string tidy(std::string v) {
    if (v == "True" || v == "TRUE") return "true";
    if (v == "False" || v == "FALSE") return "false";
    return v;
}

void take(const std::string &name, const std::string &value, Flags &flags, std::vector<std::string> &notes) {
    std::string why;
    if (checkFlag(name, tidy(value), why)) flags[name] = tidy(value);
    else notes.push_back(why);
}

// Reads the sets; `damaged` when there is a file that can't be read.
FlagSets read(const Paths &p, bool &damaged) {
    FlagSets sets;
    std::string text, why;
    damaged = false;
    if (!readFile(fileOf(p), text, 4 << 20)) return sets;
    json j = parseUntrusted(text);
    if (!j.is_object()) { damaged = true; return sets; }
    for (auto &[name, flags] : j.items()) {
        if (!flags.is_object()) continue;
        Flags good;
        for (auto &[n, v] : flags.items())
            if (v.is_string() && checkFlag(n, v, why)) good[n] = v;
        if (!good.empty()) sets[name] = good;
    }
    return sets;
}

bool write(const Paths &p, const FlagSets &sets, bool damaged, std::string &error) {
    std::error_code ec;
    if (damaged) fs::rename(fileOf(p), p.data / "flag-sets.json.damaged", ec);
    if (!ec && writeFile(fileOf(p), json(sets).dump(2, ' ', false, json::error_handler_t::replace) + "\n")) return true;
    error = "Couldn't write " + fileOf(p).string();
    return false;
}
} // namespace

bool readFlagText(const std::string &text, Flags &flags, std::vector<std::string> &notes, std::string &error) {
    flags.clear();
    notes.clear();
    size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        error = "Type or paste a flag first.";
        return false;
    }
    if (text[start] == '{' || text[start] == '[') {
        json j = parseUntrusted(text);
        if (!j.is_object()) {
            error = "That isn't a list of flags Chablis can read. Check for a missing comma or bracket.";
            return false;
        }
        for (auto &[name, v] : j.items()) {
            if (flags.size() >= kMostFlags) break;
            if (v.is_string()) take(name, v, flags, notes);
            else if (v.is_boolean() || v.is_number()) take(name, v.dump(), flags, notes);
            else notes.push_back("Left out " + name.substr(0, 60) + ": it has no plain value.");
        }
    } else {
        std::istringstream lines(text);
        for (std::string line; std::getline(lines, line) && flags.size() < kMostFlags;) {
            // Name, then the rest; quotes, "=", ":" and a last comma don't matter.
            size_t a = line.find_first_not_of(" \t\r\"");
            if (a == std::string::npos) continue;
            size_t b = line.find_first_of(" \t\r\"=:,", a);
            size_t v = b == std::string::npos ? b : line.find_first_not_of(" \t\r\"=:", b);
            std::string name = line.substr(a, b == std::string::npos ? b : b - a);
            if (v == std::string::npos) {
                notes.push_back(name.substr(0, 60) + " needs a value, like " + name.substr(0, 60) + " = true.");
                continue;
            }
            size_t end = line.find_last_not_of(" \t\r\",");
            take(name, end == std::string::npos || end < v ? "" : line.substr(v, end + 1 - v), flags, notes);
        }
    }
    if (!flags.empty()) return true;
    error = notes.empty() ? "There are no flags in that." : notes[0];
    return false;
}

std::string flagsToJson(const Flags &flags) { return json(flags).dump(2, ' ', false, json::error_handler_t::replace); }

FlagSets loadFlagSets(const Paths &paths) {
    bool damaged;
    return read(paths, damaged);
}

bool saveFlagSet(const Paths &paths, const std::string &name, const Flags &flags, std::string &error) {
    bool plain = name.find_first_not_of(' ') != std::string::npos && name.size() <= 40;
    for (unsigned char c : name) plain = plain && c >= 32 && c != 127;
    for (auto &p : presets())
        if (name == p.name) {
            error = name + " is a built-in preset. Pick another name.";
            return false;
        }
    if (!plain) error = "Give it a name of up to 40 letters.";
    else if (flags.empty()) error = "There are no flags to save.";
    else {
        bool damaged;
        FlagSets sets = read(paths, damaged);
        sets[name] = flags;
        if (sets.size() <= kMostSets) return write(paths, sets, damaged, error);
        error = "You already have " + std::to_string(kMostSets) + " saved sets. Delete one first.";
    }
    return false;
}

bool removeFlagSet(const Paths &paths, const std::string &name, std::string &error) {
    bool damaged;
    FlagSets sets = read(paths, damaged);
    return !sets.erase(name) || write(paths, sets, damaged, error);
}
