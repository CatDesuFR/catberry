#pragma once
#include <string>

// Theme files: plain .css files in <data>/themes. A file name must be a bare
// name ending in .css (no folders), so the page can't reach other files.
bool themeFileOk(const std::string &name);
// listThemes, setThemeEnabled, getQuickCss, setQuickCss, openThemesFolder.
void registerThemesRpc();
