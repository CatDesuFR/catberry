// How the launcher looks: colours, type, corners, a picture behind it. A theme is a CSS
// file of which only the variables in :root count.
#pragma once

#include "files.h"

struct Theme {
    // 0xRRGGBBAA
    uint32_t background = 0x171A14FF, sidebar = 0x12150FFF, card = 0x22271DFF, border = 0x343B2CFF, text = 0xF1F4EAFF, muted = 0xA9B29BFF,
             accent = 0xA9C25DFF, accentText = 0x1A2108FF, good = 0x9CCB6BFF, warning = 0xF0B653FF, bad = 0xFF8F80FF;
    float radius = 8, fontSize = 16, spacing = 1;     // spacing: 0.7 compact to 1.4 roomy
    float panels = 1;                                 // how solid bars and cards are, 0.3 to 1
    std::string picture;                              // behind everything; a full path, or ""
    float pictureStrength = 0.4f, pictureBlur = 0;    // 0 to 1; 0 to 40 px
    std::string font;                                 // a .ttf or .otf file, or "" for Olive's own
    bool operator==(const Theme &o) const;
};
struct ThemeColour { const char *name, *label; uint32_t Theme::*value; };
const std::vector<ThemeColour> &themeColours();

struct BuiltinTheme { const char *id, *title, *css; };
const std::vector<BuiltinTheme> &builtinThemes();

// Files named in it are looked for in `dir`, and nowhere else. Throws Fail.
// With `skipped`, a value that cannot be read is left out and named there instead.
Theme readTheme(const std::string &css, const fs::path &dir, std::string *skipped = nullptr);
// The same look with its picture and font copied into `dir`, under names that fit in a
// theme. One that cannot be read any more is left out.
Theme keepFiles(const Theme &t, const fs::path &dir);
// Only the variables. `dir`: where its picture and font are to be found by name.
std::string writeTheme(const Theme &t, const std::string &title);
std::string colourText(uint32_t c);
bool readColour(const std::string &s, uint32_t &out);
float contrast(uint32_t a, uint32_t b);  // 1 to 21

struct OwnTheme { std::string title; fs::path file; };
std::vector<OwnTheme> ownThemes(const fs::path &dir);
// Saves with copies of its picture and font beside it; the file.
fs::path saveTheme(const fs::path &dir, const Theme &t, const std::string &title);
