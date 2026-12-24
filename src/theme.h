// CSS themes: a small part of CSS, just variables in :root.
#pragma once

#include "files.h"

#include <cstdint>
#include <vector>

struct Theme {
    // 0xRRGGBBAA
    uint32_t background = 0xFAF5E4FF, sidebar = 0xF3EBCFFF, card = 0xFFFFFFFF, border = 0xE6DBB8FF, text = 0x3D3B22FF, muted = 0x666140FF,
             accent = 0xC79A2BFF, accentText = 0x2B2405FF, good = 0x5F7F35FF, warning = 0xA65E00FF, bad = 0xB23A2EFF;
    float radius = 12, fontSize = 17;
    std::string backgroundImage;  // a file next to the theme, or ""
};

struct BuiltinTheme { const char *id, *title, *css; };
const std::vector<BuiltinTheme> &builtinThemes();

// Unknown names are ignored. False, with `theme` untouched, when the CSS is broken.
bool loadTheme(const std::string &css, Theme &theme, std::string &error);
// A built-in name or a .css file.
bool loadThemeByName(const std::string &name, Theme &theme, std::string &error);
