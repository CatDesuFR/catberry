#include "logic.h"

#include "../src/version.h"

#include <cctype>
#include <map>
#include <sstream>

Prompt detectPrompt(const std::string &output) {
    size_t nl = output.find_last_of('\n');
    std::string last = nl == std::string::npos ? output : output.substr(nl + 1);
    while (!last.empty() && (last.back() == ' ' || last.back() == '\r' || last.back() == ':')) last.pop_back();
    auto ends = [&](const char *s) {
        std::string t = s;
        return last.size() >= t.size() && last.compare(last.size() - t.size(), t.size(), t) == 0;
    };
    if (ends("[y/N]")) return Prompt::YesNoDefaultNo;
    if (ends("[Y/n]")) return Prompt::YesNoDefaultYes;
    return Prompt::None;
}

static const std::string kProgress = "@catberry-progress ";

Progress latestProgress(const std::string &output) {
    Progress p;
    size_t at = output.rfind(kProgress);
    // Only whole lines, and only at the start of one.
    while (at != std::string::npos && ((at > 0 && output[at - 1] != '\n') || output.find('\n', at) == std::string::npos))
        at = at == 0 ? std::string::npos : output.rfind(kProgress, at - 1);
    if (at == std::string::npos) return p;
    std::istringstream line(output.substr(at + kProgress.size(), output.find('\n', at) - at - kProgress.size()));
    if (!(line >> p.percent)) return Progress();
    std::getline(line >> std::ws, p.what);
    while (!p.what.empty() && p.what.back() == '\r') p.what.pop_back();
    p.percent = p.percent < 0 ? -1 : p.percent > 100 ? 100 : p.percent;
    p.any = true;
    return p;
}

std::string withoutProgress(const std::string &output) {
    std::string out;
    for (size_t at = 0; at < output.size();) {
        size_t end = output.find('\n', at);
        end = end == std::string::npos ? output.size() : end + 1;
        if (output.compare(at, kProgress.size(), kProgress) != 0) out.append(output, at, end - at);
        at = end;
    }
    return out;
}

bool toolOnPlatform(const std::string &tool, bool windows) {
    if (tool == "catberry") return false;
    if (tool == "scan") return windows;
    if (tool == "roofce" || tool == "vskm" || tool == "chablis") return !windows;
    return tool == "ac" || tool == "mtools" || tool == "cbmm" || tool == "spotifyao" || tool == "olive";
}

std::vector<ToolAction> toolActions(const std::string &tool, bool windows, const std::string &vskmList) {
    std::vector<ToolAction> out;
    if (tool == "ac" || tool == "mtools" || tool == "roofce") {
        out.push_back({"Open", {tool, "gui"}, true});
    } else if ((tool == "chablis" && !windows) || tool == "olive") {
        out.push_back({"Open", {tool, "run"}, true});
    } else if (tool == "cbmm") {
        out.push_back({"Load", {"cbmm", "load"}, false});
        out.push_back({"Unload", {"cbmm", "unload"}, false});
        out.push_back({"Status", {"cbmm", "status"}, false});
    } else if (tool == "vskm") {
        // "  MF   loaded   Misc Fixes": two spaces, the name, loaded or -.
        std::istringstream lines(vskmList);
        std::string line;
        while (std::getline(lines, line)) {
            if (line.size() < 3 || line[0] != ' ' || line[1] != ' ' || line[2] == ' ') continue;
            std::istringstream words(line);
            std::string name, state;
            if (!(words >> name >> state)) continue;
            bool on = state == "loaded";
            if (!on && state != "-") continue;
            out.push_back({on ? "Turn " + name + " off" : "Turn " + name + " on", {"vskm", on ? "unload" : "load", name}, false});
        }
    } else if (tool == "scan" && windows) {
        out.push_back({"Check Roblox", {"scan", "roblox"}, false});
        out.push_back({"Check CS2", {"scan", "cs2"}, false});
        out.push_back({"Check EAC games", {"scan", "ezac"}, false});
    }
    return out;
}

VersionRow versionRow(const std::string &installed, const std::vector<std::string> &published) {
    VersionRow row;
    row.installed = installed;
    auto sorted = sortNewestFirst(published);
    if (!sorted.empty()) row.newest = sorted.front();
    Version a, b;
    row.updatable = !installed.empty() && !row.newest.empty() && parseVersion(installed, a) &&
                    parseVersion(row.newest, b) && compareVersions(a, b) < 0;
    return row;
}

// ---------------------------------------------------------------- a small JSON reader

namespace {
struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    std::string str;
    std::vector<Json> items;
    std::map<std::string, Json> fields;
};

struct Reader {
    const std::string &s;
    size_t i = 0;
    void ws() {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) i++;
    }
    bool lit(const char *t) {
        std::string x = t;
        if (s.compare(i, x.size(), x) != 0) return false;
        i += x.size();
        return true;
    }
    static void utf8(std::string &out, unsigned cp) {
        if (cp < 0x80) out += char(cp);
        else if (cp < 0x800) { out += char(0xC0 | cp >> 6); out += char(0x80 | (cp & 0x3F)); }
        else { out += char(0xE0 | cp >> 12); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    }
    bool string(std::string &out) {
        if (i >= s.size() || s[i] != '"') return false;
        i++;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') { out += c; continue; }
            if (i >= s.size()) return false;
            char e = s[i++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': case 'b': case 'f': break;
                case 'u': {
                    if (i + 4 > s.size()) return false;
                    unsigned cp = 0;
                    for (int k = 0; k < 4; k++) {
                        char h = s[i++];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= unsigned(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= unsigned(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= unsigned(h - 'A' + 10);
                        else return false;
                    }
                    utf8(out, cp);  // surrogate pairs stay two code points: fine for names and bios
                    break;
                }
                default: out += e;
            }
        }
        if (i >= s.size()) return false;
        i++;
        return true;
    }
    bool value(Json &v, int depth = 0) {
        if (depth > 32) return false;
        ws();
        if (i >= s.size()) return false;
        char c = s[i];
        if (c == '"') { v.kind = Json::String; return string(v.str); }
        if (c == '[') {
            v.kind = Json::Array;
            i++;
            ws();
            if (i < s.size() && s[i] == ']') { i++; return true; }
            while (true) {
                v.items.emplace_back();
                if (!value(v.items.back(), depth + 1)) return false;
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == ']') { i++; return true; }
                return false;
            }
        }
        if (c == '{') {
            v.kind = Json::Object;
            i++;
            ws();
            if (i < s.size() && s[i] == '}') { i++; return true; }
            while (true) {
                ws();
                std::string key;
                if (!string(key)) return false;
                ws();
                if (i >= s.size() || s[i] != ':') return false;
                i++;
                if (!value(v.fields[key], depth + 1)) return false;
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == '}') { i++; return true; }
                return false;
            }
        }
        if (lit("null")) { v.kind = Json::Null; return true; }
        if (lit("true") || lit("false")) { v.kind = Json::Bool; return true; }
        size_t start = i;
        while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '-' || s[i] == '+' ||
                                s[i] == '.' || s[i] == 'e' || s[i] == 'E'))
            i++;
        if (i == start) return false;
        v.kind = Json::Number;
        v.str = s.substr(start, i - start);
        return true;
    }
};

std::string text(const Json &obj, const char *key) {
    auto it = obj.fields.find(key);
    return it != obj.fields.end() && it->second.kind == Json::String ? it->second.str : "";
}
} // namespace

bool parseCreators(const std::string &json, std::vector<GuiCreator> &out) {
    Json root;
    Reader r{json};
    if (!r.value(root) || root.kind != Json::Array) return false;
    r.ws();
    if (r.i != json.size()) return false;
    std::vector<GuiCreator> list;
    for (const auto &e : root.items) {
        if (e.kind != Json::Object) return false;
        GuiCreator c;
        c.name = text(e, "name");
        if (c.name.empty()) return false;
        c.handle = text(e, "handle");
        c.bio = text(e, "bio");
        c.avatar = text(e, "avatar");
        c.wallpaper = text(e, "wallpaper");
        c.song = text(e, "song");
        c.songTitle = text(e, "songTitle");
        if (auto it = e.fields.find("links"); it != e.fields.end() && it->second.kind == Json::Array) {
            for (const auto &l : it->second.items) {
                if (l.kind != Json::Object) continue;
                auto label = text(l, "label"), url = text(l, "url");
                if (!label.empty() && !url.empty()) c.links.emplace_back(label, url);
            }
        }
        list.push_back(std::move(c));
    }
    out = std::move(list);
    return true;
}

std::map<std::string, std::string> parseVersionsOutput(const std::string &text) {
    std::map<std::string, std::string> out;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream words(line);
        std::string name, version, more;
        if (!(words >> name >> version)) continue;
        if (version == "not" && words >> more && more == "installed") continue;
        out[name] = version;
    }
    return out;
}

bool parseReleaseList(const std::string &json, std::vector<GuiRelease> &out) {
    Json root;
    Reader r{json};
    if (!r.value(root) || root.kind != Json::Array) return false;
    std::vector<GuiRelease> list;
    for (const auto &e : root.items) {
        if (e.kind != Json::Object) continue;
        GuiRelease rel;
        rel.tag = text(e, "tag_name");
        if (rel.tag.empty()) continue;
        rel.name = text(e, "name");
        if (rel.name.empty()) rel.name = rel.tag;
        rel.date = text(e, "published_at").substr(0, 10);
        rel.url = text(e, "html_url");
        list.push_back(std::move(rel));
    }
    out = std::move(list);
    return true;
}

std::vector<std::string> publishedVersions(const std::vector<GuiRelease> &releases, const std::string &tool) {
    std::vector<std::string> out;
    std::string prefix = tool + "-v";
    for (const auto &r : releases)
        if (r.tag.compare(0, prefix.size(), prefix) == 0) out.push_back(r.tag.substr(prefix.size()));
    return out;
}

std::string titled(const std::string &text) {
    std::string out = text;
    bool start = true;
    for (char &c : out) {
        if (start && c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        start = c == ' ' || c == '(' || c == '-' || c == '/' || c == '\n';
    }
    return out;
}

std::string questionText(const std::string &output, size_t answeredAt) {
    size_t nl = output.find_last_of('\n');
    size_t start = nl == std::string::npos ? 0 : nl + 1;
    if (answeredAt != std::string::npos && answeredAt <= output.size() && answeredAt > start) start = answeredAt;
    std::string q = output.substr(start);
    while (!q.empty() && (q.back() == ' ' || q.back() == '\r' || q.back() == ':')) q.pop_back();
    for (const char *tail : {"[y/N]", "[Y/n]"}) {
        std::string t = tail;
        if (q.size() >= t.size() && q.compare(q.size() - t.size(), t.size(), t) == 0) {
            q.erase(q.size() - t.size());
            break;
        }
    }
    while (!q.empty() && q.back() == ' ') q.pop_back();
    return q;
}
