#include "theme.h"

#include "packs.h"
#include "sha256.h"

#include <algorithm>
#include <cmath>
#include <map>

const std::vector<ThemeColour> &themeColours() {
    static const std::vector<ThemeColour> list = {
        {"--background", "Window", &Theme::background}, {"--sidebar", "Bars", &Theme::sidebar}, {"--card", "Cards", &Theme::card},
        {"--border", "Borders", &Theme::border}, {"--text", "Text", &Theme::text}, {"--muted", "Quiet text", &Theme::muted},
        {"--accent", "Main buttons", &Theme::accent}, {"--accent-text", "Text on them", &Theme::accentText},
        {"--good", "Done", &Theme::good}, {"--warning", "Warnings", &Theme::warning}, {"--bad", "Problems", &Theme::bad}};
    return list;
}
bool Theme::operator==(const Theme &o) const {
    for (auto &c : themeColours()) if (this->*c.value != o.*c.value) return false;
    return radius == o.radius && fontSize == o.fontSize && spacing == o.spacing && panels == o.panels && picture == o.picture &&
           pictureStrength == o.pictureStrength && pictureBlur == o.pictureBlur && font == o.font;
}

const std::vector<BuiltinTheme> &builtinThemes() {
    static const std::vector<BuiltinTheme> list = {
        {"olive", "Olive", ":root { --radius: 8px; }"},
        {"olive-light", "Olive Light", ":root { --background: #f6f7ef; --sidebar: #e6ead8; --card: #fffffb; --border: #cdd4b9; --text: #262d17; --muted: #586244;"
            " --accent: #5d7421; --accent-text: #ffffff; --good: #3f6d2a; --warning: #8f5600; --bad: #b0342a; }"},
        {"midnight", "Midnight", ":root { --background: #0f1220; --sidebar: #0b0d18; --card: #1a1f33; --border: #2c3452; --text: #eef1ff; --muted: #a0a9c9;"
            " --accent: #7fa2ff; --accent-text: #081030; --good: #7fd1a0; --warning: #f2c063; --bad: #ff8c9a; }"},
        {"vice", "Vice", ":root { --background: #1b1030; --sidebar: #140a26; --card: #2a1a47; --border: #47306f; --text: #fff2fb; --muted: #c3a9d8;"
            " --accent: #ff6fb5; --accent-text: #33051d; --good: #5fe0c8; --warning: #ffc46b; --bad: #ff8a7a; --radius: 14px; }"},
        {"daylight", "Daylight", ":root { --background: #f4f5f7; --sidebar: #e7e9ee; --card: #ffffff; --border: #ccd0d9; --text: #1c2029; --muted: #585f6e;"
            " --accent: #2b62c9; --accent-text: #ffffff; --good: #23703f; --warning: #8a5300; --bad: #b3261e; }"},
        {"high-contrast", "High Contrast", ":root { --background: #000000; --sidebar: #000000; --card: #0d0d0d; --border: #ffffff; --text: #ffffff; --muted: #e0e0e0;"
            " --accent: #ffe600; --accent-text: #000000; --good: #5dff7a; --warning: #ffb300; --bad: #ff8a8a; --radius: 2px; }"}};
    return list;
}

bool readColour(const std::string &v, uint32_t &out) {
    if (!v.empty() && v[0] == '#' && v.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) {
        std::string h = v.substr(1);
        if (h.size() == 3 || h.size() == 4) { std::string d; for (char c : h) d += std::string(2, c); h = d; }
        if (h.size() == 6) h += "ff";
        if (h.size() != 8) return false;
        out = uint32_t(std::stoul(h, nullptr, 16));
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
std::string colourText(uint32_t c) {
    char b[16];
    if ((c & 255) == 255) std::snprintf(b, sizeof b, "#%06x", c >> 8);
    else std::snprintf(b, sizeof b, "#%08x", c);
    return b;
}
float contrast(uint32_t a, uint32_t b) {
    auto light = [](uint32_t c) {
        float v[3];
        for (int i = 0; i < 3; i++) {
            const float s = float(c >> (24 - 8 * i) & 255) / 255;
            v[i] = s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
        }
        return 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2] + 0.05f;
    };
    const float x = light(a), y = light(b);
    return std::max(x, y) / std::min(x, y);
}

static bool number(const std::string &v, const char *unit, float lo, float hi, float &out) {
    char *end = nullptr;
    const float n = std::strtof(v.c_str(), &end);
    if (end == v.c_str() || (*end && std::string(end) != unit) || !(n >= lo && n <= hi)) return false;
    out = n;
    return true;
}
// url("name"): only a file beside the theme.
static bool fileName(std::string v, const fs::path &dir, std::string &out) {
    if (v == "none") { out.clear(); return true; }
    if (!startsWith(v, "url(") || v.back() != ')') return false;
    v = trim(v.substr(4, v.size() - 5));
    if (v.size() >= 2 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
    if (innerPath(v) != v || v[0] == '.' || v.find('/') != std::string::npos) return false;
    std::error_code ec;
    out = fs::is_regular_file(dir / path8(v), ec) ? text(dir / path8(v)) : "";
    return true;
}

Theme readTheme(const std::string &given, const fs::path &dir, std::string *skipped) {
    if (!isUtf8(given)) throw Fail("The theme is not UTF-8 text.");
    std::string css = given;
    for (size_t a; (a = css.find("/*")) != std::string::npos;) {
        const size_t b = css.find("*/", a + 2);
        css.erase(a, b == std::string::npos ? std::string::npos : b + 2 - a);
    }
    const size_t root = css.find(":root"), open = css.find('{', root == std::string::npos ? 0 : root), close = css.find('}', open == std::string::npos ? 0 : open);
    if (root == std::string::npos || open == std::string::npos || close == std::string::npos) throw Fail("The theme needs a :root { ... } block with its colours.");
    std::map<std::string, std::string> vars;
    for (auto &line : split(css.substr(open + 1, close - open - 1), ';')) {
        const size_t colon = line.find(':');
        if (colon != std::string::npos) vars[trim(line.substr(0, colon))] = trim(line.substr(colon + 1));
    }
    Theme t;
    if (vars.count("color-scheme") && startsWith(vars["color-scheme"], "light")) t = readTheme(builtinThemes()[1].css, {});
    // The themes of Olive 0.1 to 0.3 had other names for the same things.
    const bool old = vars.count("--on-accent") || vars.count("--surface");
    if (old) vars.erase("--accent-text");
    for (auto &[from, to] : {std::pair<const char *, const char *>{"--surface", "--card"}, {"--text-muted", "--muted"}, {"--on-accent", "--accent-text"}, {"--danger", "--bad"},
                             {"--success", "--good"}, {"--picture", "--background-image"}})
        if (vars.count(from) && !vars.count(to)) vars[to] = vars[from];
    if (old && !vars.count("--sidebar") && vars.count("--card")) vars["--sidebar"] = vars["--card"];
    auto value = [&](std::string v) {
        for (int i = 0; i < 8 && startsWith(v, "var(") && v.back() == ')'; i++) v = trim(vars[trim(v.substr(4, v.size() - 5))]);
        return v;
    };
    std::map<std::string, uint32_t Theme::*> colours;
    for (auto &c : themeColours()) colours[c.name] = c.value;
    const auto given_ = vars;
    for (auto &[key, raw] : given_) {
        const std::string v = value(raw);
        bool ok = true;
        if (colours.count(key)) ok = readColour(v, t.*colours[key]);
        else if (key == "--radius") ok = number(v, "px", 0, 40, t.radius);
        else if (key == "--font-size") ok = number(v, "px", 10, 32, t.fontSize), t.fontSize = std::clamp(t.fontSize, 12.0f, 28.0f);
        else if (key == "--spacing" && !old) ok = number(v, "", 0.7f, 1.4f, t.spacing);
        else if (key == "--panels") ok = number(v, "", 0.3f, 1, t.panels);
        else if (key == "--background-image") ok = fileName(v, dir, t.picture);
        else if (key == "--picture-strength") ok = number(v, "", 0, 1, t.pictureStrength);
        else if (key == "--picture-blur") ok = number(v, "px", 0, 40, t.pictureBlur);
        else if (key == "--font") ok = fileName(v, dir, t.font);
        if (!ok && skipped) *skipped += (skipped->empty() ? "" : ", ") + key;
        else if (!ok) throw Fail("The theme has a value Olive cannot read: " + (key + ": " + raw).substr(0, 80));
    }
    return t;
}

std::string writeTheme(const Theme &t, const std::string &title) {
    std::string out = ":root {\n  --name: \"" + title + "\";\n";
    auto line = [&](const std::string &k, const std::string &v) { out += "  " + k + ": " + v + ";\n"; };
    auto num = [](float v) { char b[32]; const long n = std::lround(v * 100); std::snprintf(b, sizeof b, "%ld.%02ld", n / 100, n % 100); return std::string(b); };
    for (auto &c : themeColours()) line(c.name, colourText(t.*c.value));
    line("--radius", num(t.radius) + "px");
    line("--font-size", num(t.fontSize) + "px");
    line("--spacing", num(t.spacing));
    line("--panels", num(t.panels));
    if (!t.picture.empty()) line("--background-image", "url(\"" + text(path8(t.picture).filename()) + "\")"), line("--picture-strength", num(t.pictureStrength)), line("--picture-blur", num(t.pictureBlur) + "px");
    if (!t.font.empty()) line("--font", "url(\"" + text(path8(t.font).filename()) + "\")");
    return out + "}\n";
}

static std::string ending(const fs::path &file) {
    std::string out = ".";
    for (char c : lower(text(file.extension()))) if (isalnum((unsigned char)c) && (unsigned char)c < 128) out += c;
    return out.size() > 1 && out.size() < 8 ? out : "";
}
Theme keepFiles(const Theme &given, const fs::path &dir) {
    Theme t = given;
    for (auto *file : {&t.picture, &t.font}) {
        if (file->empty()) continue;
        std::string data;
        if (!readFile(path8(*file), data, 200u << 20)) { file->clear(); continue; }
        const fs::path to = dir / path8((file == &t.font ? "font-" : "background-") + sha256Hex(data).substr(0, 12) + ending(path8(*file)));
        std::error_code ec;
        if (!fs::exists(to, ec)) writeWhole(to, data);
        *file = text(to);
    }
    return t;
}

std::vector<OwnTheme> ownThemes(const fs::path &dir) {
    std::vector<OwnTheme> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (lower(text(it->path().extension())) != ".css") continue;
        std::string title = text(it->path().stem());
        const std::string css = readOrEmpty(it->path(), 1 << 20);
        const size_t at = css.find("--name:");
        if (at != std::string::npos && isUtf8(css)) {
            const size_t a = css.find('"', at), b = css.find('"', a == std::string::npos ? a : a + 1);
            if (b != std::string::npos && b > a + 1 && b - a < 80) title = css.substr(a + 1, b - a - 1);
        }
        out.push_back({title, it->path()});
    }
    std::sort(out.begin(), out.end(), [](auto &a, auto &b) { return lower(a.title) < lower(b.title); });
    return out;
}

fs::path saveTheme(const fs::path &dir, const Theme &given, const std::string &wanted) {
    std::string title;
    for (char c : trim(wanted)) if (c != '"' && c != '\\' && c != ';' && c != '{' && c != '}' && c != '*' && (unsigned char)c >= 32) title += c;
    title = cut(title, 60);
    if (title.empty() || !isUtf8(title)) throw Fail("Give the theme a name.");
    Theme t = given;
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string id = slug(title);
    for (auto *file : {&t.picture, &t.font}) {
        if (file->empty()) continue;
        const fs::path from = path8(*file), to = dir / path8(id + (file == &t.font ? "-font" : "") + ending(from));
        if (!fs::equivalent(from, to, ec)) {
            std::string data;
            if (!readFile(from, data, 200u << 20)) throw Fail("Could not read " + *file + ".");
            writeWhole(to, data);
        }
        *file = text(to);
    }
    const fs::path out = dir / path8(id + ".css");
    writeWhole(out, writeTheme(t, title));
    return out;
}
