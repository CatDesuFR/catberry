// CSS themes: a small part of CSS, just variables in :root.
#pragma once

#include "files.h"

#include <cstdint>
#include <vector>

struct Theme {
    // 0xRRGGBBAA
    uint32_t background = 0x202020FF, sidebar = 0x1A1A1AFF, card = 0x2B2B2BFF, border = 0x3A3A3AFF, text = 0xFFFFFFFF, muted = 0xB9B5AAFF,
             accent = 0xE6C35CFF, accentText = 0x241C04FF, good = 0xA9CF6EFF, warning = 0xF2B84FFF, bad = 0xFF9085FF;
    float radius = 7, fontSize = 16;
    std::string backgroundImage;  // a file next to the theme, or ""
};

struct BuiltinTheme { const char *id, *title, *css; };
const std::vector<BuiltinTheme> &builtinThemes();

// Unknown names are ignored. False, with `theme` untouched, when the CSS is broken.
bool loadTheme(const std::string &css, Theme &theme, std::string &error);
// A built-in name or a .css file.
bool loadThemeByName(const std::string &name, Theme &theme, std::string &error);
