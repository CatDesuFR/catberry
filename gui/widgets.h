// The small pieces every page is made of.
#pragma once

#include "../src/packs.h"
#include "../src/theme.h"
#include "app.h"

extern Theme g_theme;
extern float g_scale;

float px(float v);
ImVec4 rgba(uint32_t c, float a = 1);
ImU32 col(uint32_t c, float a = 1);
ImVec4 blend(uint32_t a, uint32_t b, float t);
void applyTheme();
bool fontUsable(const std::string &data);

void big(const std::string &text, float more = 6);
void muted(const std::string &text);
void small(const std::string &text);
void coloured(uint32_t c, const std::string &text);
void plain(const std::string &text);  // wrapped
bool primary(const std::string &text, ImVec2 size = {0, 0});
bool button(const std::string &text, bool enabled = true);
// The next button goes beside the last one, or under it when there is no room.
void beside(const std::string &next);
void beginCard(const std::string &id);
void endCard();
// A card with a name and what it does, and a control `width` wide at its right.
void beginRow(const std::string &id, const std::string &title, const std::string &about, float width);
void sameRow();  // a second control in it
void endRow();
void section(const std::string &title, const std::string &about = "");
bool toggle(const char *id, bool *on);
bool switchRow(const std::string &id, const std::string &title, const std::string &about, bool on, bool &out);
bool tick(const std::string &label, bool *on);
bool input(const char *id, const char *hint, std::string &text, ImGuiInputTextFlags flags = 0);
bool slider(const char *id, float *v, float lo, float hi, const char *format);
bool colourEdit(const char *id, uint32_t &c);
bool colourEdit(const char *id, Rgb &c);
std::string shorten(const std::string &text, float width);
float buttonWidth(const std::string &text);

enum class Icon { Play, Layers, Picture, Speaker, Blocks, Sliders, Keys, Eye, Disk, Link, Drop, Info };
void icon(Icon which, ImVec2 at, float size, ImU32 c);
