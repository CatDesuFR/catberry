#include "theme.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace {
std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool colour(const std::string &v, uint32_t &out) {
    if (v[0] == '#' && v.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) {
        std::string h = v.substr(1);
        if (h.size() == 3 || h.size() == 4) { std::string d; for (char c : h) d += std::string(2, c); h = d; }
        if (h.size() == 6) h += "ff";
        if (h.size() != 8) return false;
        out = uint32_t(std::strtoul(h.c_str(), nullptr, 16));
        return true;
    }
    int r, g, b, used = 0;
    float a = 1;
    if (std::sscanf(v.c_str(), "rgb( %d , %d , %d )%n", &r, &g, &b, &used) != 3 || !used) {
        used = 0;
        if (std::sscanf(v.c_str(), "rgba( %d , %d , %d , %f )%n", &r, &g, &b, &a, &used) != 4 || !used) return false;
    }
    if (size_t(used) != v.size() || r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255 || !(a >= 0 && a <= 1)) return false;
    out = uint32_t(r) << 24 | uint32_t(g) << 16 | uint32_t(b) << 8 | uint32_t(a * 255 + .5f);
    return true;
}

bool pixels(const std::string &v, float lo, float hi, float &out) {
    char *end = nullptr;
    float n = std::strtof(v.c_str(), &end);
    if (end == v.c_str() || (std::string(end) != "px" && *end) || !(n >= lo && n <= hi)) return false;
    out = n;
    return true;
}

bool picture(std::string v, std::string &out) {
    if (v == "none") { out.clear(); return true; }
    if (v.rfind("url(", 0) != 0 || v.back() != ')') return false;
    v = trim(v.substr(4, v.size() - 5));
    if (v.size() >= 2 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
    // Only a file next to the theme.
    if (v.empty() || v[0] == '.' || v.find_first_of("/\\:") != std::string::npos) return false;
    out = v;
    return true;
}
} // namespace

const std::vector<BuiltinTheme> &builtinThemes() {
    static const std::vector<BuiltinTheme> list = {
        {"chablis-dark", "Chablis Dark", ":root { --radius: 7px; }"},
        {"white-wine", "White Wine", ":root { --background: #faf5e4; --sidebar: #f3ebcf; --card: #ffffff; --border: #e6dbb8; --text: #3d3b22; --muted: #666140;"
            " --accent: #c79a2b; --accent-text: #2b2405; --good: #5f7f35; --warning: #a65e00; --bad: #b23a2e; }"},
        {"rose", "Ros\xC3\xA9", ":root { --background: #fdf1ee; --sidebar: #f9e2dd; --card: #ffffff; --border: #efccc5; --text: #43282a; --muted: #7d565a;"
            " --accent: #e08a86; --accent-text: #2e0d0d; --good: #4f7a3d; --warning: #9c5a00; --bad: #b0303a; }"},
        {"cellar", "Cellar", ":root { --background: #1d1b14; --sidebar: #17150f; --card: #29261c; --border: #423d2c; --text: #f4ecd2; --muted: #b9ae8a;"
            " --accent: #dcb64e; --accent-text: #221b04; --good: #a9c97a; --warning: #f0b45c; --bad: #f29488; }"},
    };
    return list;
}

bool loadTheme(const std::string &given, Theme &theme, std::string &error) {
    std::string css = given;
    for (size_t a; (a = css.find("/*")) != std::string::npos;) {
        size_t b = css.find("*/", a + 2);
        css.erase(a, b == std::string::npos ? std::string::npos : b + 2 - a);
    }
    size_t root = css.find(":root"), open = css.find('{', root == std::string::npos ? 0 : root), close = css.find('}', open == std::string::npos ? 0 : open);
    if (root == std::string::npos || open == std::string::npos || close == std::string::npos) {
        error = "The theme needs a :root { ... } block with its colours.";
        return false;
    }
    Theme t;
    std::map<std::string, uint32_t *> colours = {
        {"--background", &t.background}, {"--sidebar", &t.sidebar}, {"--card", &t.card}, {"--border", &t.border}, {"--text", &t.text},
        {"--muted", &t.muted}, {"--accent", &t.accent}, {"--accent-text", &t.accentText}, {"--good", &t.good}, {"--warning", &t.warning}, {"--bad", &t.bad}};
    std::string body = css.substr(open + 1, close - open - 1);
    for (size_t at = 0; at < body.size();) {
        size_t end = std::min(body.find(';', at), body.size());
        std::string line = trim(body.substr(at, end - at));
        at = end + 1;
        size_t colon = line.find(':');
        if (line.empty()) continue;
        std::string key = trim(line.substr(0, colon)), value = colon == std::string::npos ? "" : trim(line.substr(colon + 1));
        bool ok = !value.empty();
        if (ok && colours.count(key)) ok = colour(value, *colours[key]);
        else if (ok && key == "--radius") ok = pixels(value, 0, 40, t.radius);
        else if (ok && key == "--font-size") ok = pixels(value, 12, 28, t.fontSize);
        else if (ok && key == "--background-image") ok = picture(value, t.backgroundImage);
        if (!ok) { error = "The theme has a value Chablis can't read: " + line.substr(0, 80); return false; }
    }
    theme = t;
    return true;
}

bool loadThemeByName(const std::string &name, Theme &theme, std::string &error) {
    for (auto &b : builtinThemes()) if (name == b.id) return loadTheme(b.css, theme, error);
    std::string css;
    if (name.size() < 5 || name.compare(name.size() - 4, 4, ".css") != 0 || !readFile(name, css, 1 << 20)) {
        error = "Couldn't find the theme " + name + ".";
        return false;
    }
    Theme t;
    if (!loadTheme(css, t, error)) return false;
    if (!t.backgroundImage.empty()) t.backgroundImage = (fs::path(name).parent_path() / t.backgroundImage).string();
    theme = t;
    return true;
}
