#include "sober.h"

#include "json.hpp"

#include <cstdlib>
#include <cstring>

using nlohmann::json;

namespace {
// Finds the value of a top-level key in JSON text that may hold comments, so
// it can be replaced without touching anything else. The text must be valid.
struct Span { size_t start = 0, end = 0, key = 0, comma = std::string::npos; };  // `comma`: the one before the key

size_t skipBlank(const std::string &s, size_t i) {
    while (i < s.size()) {
        if (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r') ++i;
        else if (s.compare(i, 2, "//") == 0) while (i < s.size() && s[i] != '\n') ++i;
        else if (s.compare(i, 2, "/*") == 0) {
            size_t e = s.find("*/", i + 2);
            i = e == std::string::npos ? s.size() : e + 2;
        } else break;
    }
    return i;
}

size_t skipString(const std::string &s, size_t i) {
    for (++i; i < s.size() && s[i] != '"'; ++i)
        if (s[i] == '\\') ++i;
    return i + 1;
}

size_t skipValue(const std::string &s, size_t i) {
    if (s[i] == '"') return skipString(s, i);
    if (s[i] == '{' || s[i] == '[') {
        int depth = 0;
        while (i < s.size()) {
            i = skipBlank(s, i);
            if (i >= s.size()) break;
            if (s[i] == '"') { i = skipString(s, i); continue; }
            if (s[i] == '{' || s[i] == '[') ++depth;
            if ((s[i] == '}' || s[i] == ']') && --depth == 0) return i + 1;
            ++i;
        }
        return i;
    }
    while (i < s.size() && !std::strchr(",}] \t\r\n/", s[i])) ++i;
    return i;
}

bool findKey(const std::string &s, const std::string &key, Span &out) {
    size_t i = skipBlank(s, 0);
    if (i >= s.size() || s[i] != '{') return false;
    ++i;
    size_t comma = std::string::npos;
    while (true) {
        i = skipBlank(s, i);
        if (i < s.size() && s[i] == ',') { comma = i; i = skipBlank(s, i + 1); }
        if (i >= s.size() || s[i] != '"') return false;
        size_t k = i;
        i = skipString(s, i);
        bool match = s.compare(k, i - k, json(key).dump()) == 0;
        i = skipBlank(s, i);
        if (i >= s.size() || s[i] != ':') return false;
        i = skipBlank(s, i + 1);
        if (i >= s.size()) return false;
        size_t end = skipValue(s, i);
        if (match) { out = {i, end, k, comma}; return true; }
        i = end;
    }
}

bool load(const Paths &paths, std::string &text, json &parsed, std::string &error) {
    if (!readFile(paths.soberConfig, text)) {
        error = "Couldn't read Sober's settings. Open Sober once, then try again.";
        return false;
    }
    parsed = json::parse(text, nullptr, false, true);
    if (parsed.is_object()) return true;
    error = "Sober's settings file is damaged, so Chablis left it alone: " + paths.soberConfig.string();
    return false;
}

bool writeConfig(const Paths &paths, const std::string &text, const json &want, std::string &error) {
    // Never write something Sober can't read.
    if (json::parse(text, nullptr, false, true) != want) error = "Couldn't change Sober's settings safely, so nothing was changed.";
    else if (!backupOnce(paths.soberConfig, paths.backups()) || !writeFile(paths.soberConfig, text)) error = "Couldn't write " + paths.soberConfig.string();
    else return true;
    return false;
}

bool replaceKey(const Paths &paths, const std::string &key, const json &value, std::string &error) {
    std::string text;
    json parsed;
    if (!load(paths, text, parsed, error)) return false;
    if (parsed.contains(key) && parsed[key] == value) return true;
    std::string dumped = value.dump(4);
    for (size_t i = 0; (i = dumped.find('\n', i)) != std::string::npos; i += 5) dumped.insert(i + 1, "    ");
    Span at;
    if (findKey(text, key, at)) {
        text.replace(at.start, at.end - at.start, dumped);
    } else {
        size_t open = skipBlank(text, 0);
        text.insert(open + 1, "\n    " + json(key).dump() + ": " + dumped + (parsed.empty() ? "\n" : ","));
    }
    parsed[key] = value;
    return writeConfig(paths, text, parsed, error);
}

bool isWhole(const std::string &v) {
    size_t i = v[0] == '-' ? 1 : 0;
    return v.size() > i && v.size() < 16 && v.find_first_not_of("0123456789", i) == std::string::npos;
}

const std::string kCap = "<int name=\"FramerateCap\">";
bool findCap(const std::string &xml, Span &at) {
    size_t i = xml.find(kCap);
    if (i == std::string::npos) return false;
    at.start = i + kCap.size();
    at.end = xml.find('<', at.start);
    return at.end != std::string::npos;
}
} // namespace

bool readFlags(const Paths &paths, Flags &flags, std::string &error) {
    std::string text;
    json j;
    flags.clear();
    if (!load(paths, text, j, error)) return false;
    if (!j.contains("fflags") || !j["fflags"].is_object()) return true;
    for (auto &[name, v] : j["fflags"].items()) flags[name] = v.is_string() ? v.get<std::string>() : v.dump();
    return true;
}

bool setFlags(const Paths &paths, const Flags &flags, std::string &error) {
    json j = json::object();
    for (auto &[name, v] : flags) {
        if (v == "true" || v == "false") j[name] = v == "true";
        else if (!v.empty() && isWhole(v)) j[name] = std::stoll(v);
        else j[name] = v;
    }
    return replaceKey(paths, "fflags", j, error);
}

bool readCloseOnLeave(const Paths &paths, bool otherwise) {
    std::string text, error;
    json j;
    if (!load(paths, text, j, error) || !j.contains("close_on_leave") || !j["close_on_leave"].is_boolean()) return otherwise;
    return j["close_on_leave"];
}

bool setCloseOnLeave(const Paths &paths, bool on, std::string &error) {
    return replaceKey(paths, "close_on_leave", on, error);
}

bool unsetCloseOnLeave(const Paths &paths, std::string &error) {
    std::string text;
    json j;
    Span at;
    if (!load(paths, text, j, error)) return false;
    if (!findKey(text, "close_on_leave", at)) return true;
    size_t next = skipBlank(text, at.end);
    if (next < text.size() && text[next] == ',') text.erase(at.key, next + 1 - at.key);
    else {
        text.erase(at.key, at.end - at.key);
        if (at.comma != std::string::npos) text.erase(at.comma, 1);
    }
    j.erase("close_on_leave");
    return writeConfig(paths, text, j, error);
}

int readFpsCap(const Paths &paths) {
    std::string xml;
    Span at;
    if (!readFile(paths.basicSettings, xml) || !findCap(xml, at)) return 0;
    return std::atoi(xml.substr(at.start, at.end - at.start).c_str());
}

bool setFpsCap(const Paths &paths, int fps, std::string &error) {
    if (fps < kMinFps || fps > kMaxFps) {
        error = "The frame rate cap must be between " + std::to_string(kMinFps) + " and " + std::to_string(kMaxFps) + ".";
        return false;
    }
    std::string xml;
    Span at;
    if (!readFile(paths.basicSettings, xml) || !findCap(xml, at)) {
        error = "Couldn't find Roblox's frame rate setting. Join a game once in Sober, then try again.";
        return false;
    }
    if (std::atoi(xml.substr(at.start, at.end - at.start).c_str()) == fps) return true;
    xml.replace(at.start, at.end - at.start, std::to_string(fps));
    if (backupOnce(paths.basicSettings, paths.backups()) && writeFile(paths.basicSettings, xml)) return true;
    error = "Couldn't write " + paths.basicSettings.string();
    return false;
}

bool restoreFpsCap(const Paths &paths, const fs::path &backup, std::string &error) {
    std::string old, xml;
    Span from, to;
    if (!readFile(backup, old) || !findCap(old, from)) return true;  // nothing of ours to undo
    if (readFile(paths.basicSettings, xml) && findCap(xml, to)) {
        xml.replace(to.start, to.end - to.start, old.substr(from.start, from.end - from.start));
        if (writeFile(paths.basicSettings, xml)) return true;
    }
    error = "Couldn't put the frame rate cap back in " + paths.basicSettings.string();
    return false;
}
