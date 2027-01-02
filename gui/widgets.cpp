#include "widgets.h"

#include "font.h"

#include <algorithm>
#include <cmath>
#include <cstring>

Theme g_theme;
float g_scale = 1;

float px(float v) { return std::round(v * g_scale); }
ImVec4 rgba(uint32_t c, float a) { return {float(c >> 24 & 255) / 255, float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255 * a}; }
ImU32 col(uint32_t c, float a) { return ImGui::ColorConvertFloat4ToU32(rgba(c, a)); }
ImVec4 blend(uint32_t a, uint32_t b, float t) {
    const ImVec4 x = rgba(a), y = rgba(b);
    return {x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, 1};
}

// ImGui reads fonts without many checks: a damaged file is turned away before.
bool fontUsable(const std::string &d) {
    auto u16 = [&](size_t at) { return at + 2 <= d.size() ? uint32_t((unsigned char)d[at]) << 8 | (unsigned char)d[at + 1] : 0u; };
    auto u32 = [&](size_t at) { return u16(at) << 16 | u16(at + 2); };
    if (d.size() < 1000 || (u32(0) != 0x00010000 && d.compare(0, 4, "OTTO") && d.compare(0, 4, "true"))) return false;
    const uint32_t tables = u16(4);
    std::string found;
    for (uint32_t i = 0; i < tables; i++) {
        const size_t at = 12 + size_t(i) * 16;
        if (at + 16 > d.size()) return false;
        const uint64_t from = u32(at + 8), length = u32(at + 12);
        if (from + length > d.size()) return false;
        found += d.substr(at, 4) + "|";
    }
    for (const char *need : {"cmap", "head", "hhea", "hmtx", "maxp"}) if (found.find(need) == std::string::npos) return false;
    return found.find("CFF |") != std::string::npos || (found.find("glyf") != std::string::npos && found.find("loca") != std::string::npos);
}

static void applyFont() {
    static std::string now = "-";
    if (now == g_theme.font) return;
    now = g_theme.font;
    auto &io = ImGui::GetIO();
    io.Fonts->Clear();
    ImFont *font = nullptr;
    static std::string data;  // ImGui reads it as long as the font is there
    if (!now.empty() && readFile(path8(now), data, 64 << 20) && fontUsable(data)) {
        ImFontConfig c;
        c.FontDataOwnedByAtlas = false;
        font = io.Fonts->AddFontFromMemoryTTF(&data[0], int(data.size()), 17.f, &c);
    }
    ImFontConfig c;
    c.MergeMode = font != nullptr;  // what the player's font lacks comes from Olive's own
    ImFont *own = io.Fonts->AddFontFromMemoryCompressedTTF(roboto_compressed_data, int(roboto_compressed_size), 17.f, &c);
    io.FontDefault = font ? font : own;
}

void applyTheme() {
    applyFont();
    auto &st = ImGui::GetStyle();
    st = ImGuiStyle();
    const float s = g_theme.spacing;
    st.WindowPadding = {16 * s, 13 * s};
    st.FramePadding = {12 * s, 7 * s};
    st.ItemSpacing = {9 * s, 7 * s};
    st.ItemInnerSpacing = {8 * s, 5 * s};
    st.WindowRounding = st.ChildRounding = st.PopupRounding = g_theme.radius;
    st.FrameRounding = st.GrabRounding = std::min(g_theme.radius, 12.f);
    st.WindowBorderSize = 0;
    st.ChildBorderSize = st.FrameBorderSize = st.PopupBorderSize = 1;
    st.ScrollbarSize = 11;
    auto *c = st.Colors;
    c[ImGuiCol_Text] = rgba(g_theme.text);
    c[ImGuiCol_TextDisabled] = rgba(g_theme.muted);
    c[ImGuiCol_WindowBg] = rgba(g_theme.background);
    c[ImGuiCol_PopupBg] = rgba(g_theme.card | 255);
    c[ImGuiCol_ChildBg] = {0, 0, 0, 0};
    c[ImGuiCol_Border] = rgba(g_theme.border);
    c[ImGuiCol_Button] = c[ImGuiCol_FrameBg] = blend(g_theme.card, g_theme.border, .45f);
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_FrameBgHovered] = blend(g_theme.card, g_theme.border, .8f);
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_FrameBgActive] = rgba(g_theme.border);
    c[ImGuiCol_Header] = rgba(g_theme.accent, .30f);
    c[ImGuiCol_HeaderHovered] = rgba(g_theme.accent, .18f);
    c[ImGuiCol_HeaderActive] = rgba(g_theme.accent, .40f);
    c[ImGuiCol_Tab] = c[ImGuiCol_Button];
    c[ImGuiCol_TabHovered] = c[ImGuiCol_ButtonHovered];
    c[ImGuiCol_TabSelected] = blend(g_theme.card, g_theme.accent, .35f);
    c[ImGuiCol_TabSelectedOverline] = rgba(g_theme.accent);
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive] = rgba(g_theme.accent);
    c[ImGuiCol_PlotHistogram] = rgba(g_theme.accent);
    c[ImGuiCol_Separator] = rgba(g_theme.border);
    c[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
    c[ImGuiCol_ScrollbarGrab] = rgba(g_theme.muted, .35f);
    c[ImGuiCol_ScrollbarGrabHovered] = rgba(g_theme.muted, .55f);
    c[ImGuiCol_ScrollbarGrabActive] = rgba(g_theme.muted, .7f);
    c[ImGuiCol_NavCursor] = rgba(g_theme.accent);
    c[ImGuiCol_TextSelectedBg] = rgba(g_theme.accent, .35f);
    c[ImGuiCol_ModalWindowDimBg] = {0, 0, 0, .5f};
    st.ScaleAllSizes(g_scale);
    st.FontSizeBase = g_theme.fontSize;
    st.FontScaleDpi = g_scale;
}

void plain(const std::string &text) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str(), text.c_str() + text.size());
    ImGui::PopTextWrapPos();
}
void big(const std::string &text, float more) {
    ImGui::PushFont(nullptr, g_theme.fontSize + more);
    plain(text);
    ImGui::PopFont();
}
void coloured(uint32_t c, const std::string &text) {
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(c));
    // Keeps a wrap position set outside.
    if (ImGui::GetCurrentContext() && !text.empty()) ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}
void muted(const std::string &text) { coloured(g_theme.muted, text); }
void small(const std::string &text) {
    ImGui::PushFont(nullptr, g_theme.fontSize - 2);
    muted(text);
    ImGui::PopFont();
}
bool primary(const std::string &text, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, rgba(g_theme.accent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, blend(g_theme.accent, g_theme.accentText, .12f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, blend(g_theme.accent, g_theme.accentText, .2f));
    ImGui::PushStyleColor(ImGuiCol_Text, rgba(g_theme.accentText));
    const bool hit = ImGui::Button(text.c_str(), size);
    ImGui::PopStyleColor(4);
    return hit;
}
bool button(const std::string &text, bool enabled) {
    ImGui::BeginDisabled(!enabled);
    const bool hit = ImGui::Button(text.c_str());
    ImGui::EndDisabled();
    return hit;
}
float buttonWidth(const std::string &text) {
    return ImGui::CalcTextSize(text.c_str(), nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2;
}
void beside(const std::string &next) {
    const float right = ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + buttonWidth(next);
    if (right <= ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x) ImGui::SameLine();
}
void beginCard(const std::string &id) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(g_theme.card, g_theme.panels));
    ImGui::BeginChild(id.c_str(), {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
}
void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleColor();
}
static float g_rowY = 0;
void sameRow() { ImGui::SameLine(), ImGui::SetCursorPosY(g_rowY); }
void beginRow(const std::string &id, const std::string &title, const std::string &about, float width) {
    beginCard(id);
    const float room = ImGui::GetContentRegionAvail().x;
    const bool under = room - width < px(190);
    // A title alone sits level with the control beside it.
    if (about.empty() && !under) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - ImGui::GetTextLineHeight()) / 2);
    const float top = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(under ? 0 : ImGui::GetCursorPosX() + room - width - px(20));
    ImGui::TextWrapped("%s", title.c_str());
    if (!about.empty()) small(about);
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    if (!under) {
        const float h = ImGui::GetItemRectSize().y;
        ImGui::SameLine(ImGui::GetWindowWidth() - width - ImGui::GetStyle().WindowPadding.x);
        ImGui::SetCursorPosY(top + (about.empty() ? (h - ImGui::GetFrameHeight()) / 2 : std::max(0.f, (h - ImGui::GetFrameHeight()) / 2)));
    }
    g_rowY = ImGui::GetCursorPosY();
    ImGui::SetNextItemWidth(std::min(width, room));
}
void endRow() { endCard(); }
void section(const std::string &title, const std::string &about) {
    ImGui::Dummy({0, px(6)});
    big(title, 2);
    if (!about.empty()) muted(about);
}
bool toggle(const char *id, bool *on) {
    const ImVec2 size{px(46), px(26)}, at = ImGui::GetCursorScreenPos();
    const bool hit = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
    if (hit) *on = !*on;
    auto *d = ImGui::GetWindowDrawList();
    const float a = ImGui::GetStyle().Alpha;
    d->AddRectFilled(at, {at.x + size.x, at.y + size.y}, *on ? col(g_theme.accent, a) : col(g_theme.muted, .45f * a), size.y / 2);
    const float r = size.y / 2 - px(3);
    d->AddCircleFilled({*on ? at.x + size.x - size.y / 2 : at.x + size.y / 2, at.y + size.y / 2}, r, *on ? col(g_theme.accentText, a) : col(0xFFFFFFFF, a), 24);
    if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)
        d->AddRect({at.x - px(2), at.y - px(2)}, {at.x + size.x + px(2), at.y + size.y + px(2)}, col(g_theme.text), size.y / 2);
    return hit;
}
bool switchRow(const std::string &id, const std::string &title, const std::string &about, bool on, bool &out) {
    beginRow(id, title, about, px(46));
    const bool hit = toggle("##on", &on);
    endRow();
    if (hit) out = on;
    return hit;
}
bool tick(const std::string &label, bool *on) {
    ImGui::PushStyleColor(ImGuiCol_Border, rgba(g_theme.muted));
    const bool hit = ImGui::Checkbox(label.c_str(), on);
    ImGui::PopStyleColor();
    return hit;
}
static int grow(ImGuiInputTextCallbackData *d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto *s = static_cast<std::string *>(d->UserData);
        s->resize(size_t(d->BufTextLen));
        d->Buf = &(*s)[0];
    }
    return 0;
}
bool input(const char *id, const char *hint, std::string &text, ImGuiInputTextFlags flags) {
    return ImGui::InputTextWithHint(id, hint, &text[0], text.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, grow, &text);
}
bool slider(const char *id, float *v, float lo, float hi, const char *format) { return ImGui::SliderFloat(id, v, lo, hi, format, ImGuiSliderFlags_AlwaysClamp); }

bool colourEdit(const char *id, uint32_t &c) {
    ImVec4 v = rgba(c);
    if (!ImGui::ColorEdit4(id, &v.x, ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf)) return false;
    auto part = [](float f) { return uint32_t(std::lround(std::clamp(f, 0.f, 1.f) * 255)); };
    c = part(v.x) << 24 | part(v.y) << 16 | part(v.z) << 8 | part(v.w);
    return true;
}
bool colourEdit(const char *id, Rgb &c) {
    float v[3] = {float(c[0]) / 255, float(c[1]) / 255, float(c[2]) / 255};
    if (!ImGui::ColorEdit3(id, v, ImGuiColorEditFlags_DisplayHex)) return false;
    for (size_t i = 0; i < 3; i++) c[i] = int(std::lround(std::clamp(v[i], 0.f, 1.f) * 255));
    return true;
}
std::string shorten(const std::string &text, float width) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
    std::string s = text;
    while (!s.empty() && ImGui::CalcTextSize((s + "...").c_str()).x > width) {
        s.pop_back();
        while (!s.empty() && !isUtf8(s)) s.pop_back();
    }
    return s + "...";
}

void icon(Icon which, ImVec2 at, float s, ImU32 c) {
    auto *d = ImGui::GetWindowDrawList();
    const float t = std::max(1.4f, s * .085f);
    auto P = [&](float x, float y) { return ImVec2{at.x + x * s, at.y + y * s}; };
    auto line = [&](float x0, float y0, float x1, float y1) { d->AddLine(P(x0, y0), P(x1, y1), c, t); };
    auto box = [&](float x0, float y0, float x1, float y1) { d->AddRect(P(x0, y0), P(x1, y1), c, s * .08f, 0, t); };
    switch (which) {
    case Icon::Play: d->AddTriangleFilled(P(.24f, .14f), P(.88f, .5f), P(.24f, .86f), c); break;
    case Icon::Layers:
        for (float y : {.3f, .52f, .74f}) {
            d->PathLineTo(P(.1f, y)), d->PathLineTo(P(.5f, y + .18f)), d->PathLineTo(P(.9f, y));
            if (y < .4f) d->PathLineTo(P(.5f, y - .18f));
            d->PathStroke(c, y < .4f ? ImDrawFlags_Closed : 0, t);
        }
        break;
    case Icon::Picture:
        box(.08f, .16f, .92f, .84f);
        d->AddCircleFilled(P(.32f, .38f), s * .08f, c);
        for (ImVec2 q : {P(.12f, .76f), P(.42f, .55f), P(.56f, .66f), P(.70f, .46f), P(.88f, .68f)}) d->PathLineTo(q);
        d->PathStroke(c, 0, t);
        break;
    case Icon::Speaker:
        for (ImVec2 q : {P(.08f, .37f), P(.27f, .37f), P(.5f, .17f), P(.5f, .83f), P(.27f, .63f), P(.08f, .63f)}) d->PathLineTo(q);
        d->PathFillConcave(c);
        for (float q : {.17f, .33f}) d->PathArcTo(P(.55f, .5f), s * q, -.85f, .85f, 12), d->PathStroke(c, 0, t);
        break;
    case Icon::Blocks: box(.1f, .1f, .44f, .44f), box(.56f, .1f, .9f, .44f), box(.1f, .56f, .44f, .9f), d->AddRectFilled(P(.56f, .56f), P(.9f, .9f), c, s * .08f); break;
    case Icon::Sliders:
        for (int i = 0; i < 3; i++) {
            const float y = .22f + .28f * float(i);
            line(.08f, y, .92f, y);
            d->AddCircleFilled(P(i == 1 ? .66f : .34f, y), s * .11f, c);
        }
        break;
    case Icon::Keys:
        box(.05f, .22f, .95f, .78f);
        for (float x : {.22f, .41f, .6f, .79f}) d->AddCircleFilled(P(x, .4f), s * .05f, c);
        line(.28f, .62f, .72f, .62f);
        break;
    case Icon::Eye:
        d->PathArcTo(P(.5f, .8f), s * .52f, -2.47f, -.67f, 20), d->PathStroke(c, 0, t);
        d->PathArcTo(P(.5f, .2f), s * .52f, .67f, 2.47f, 20), d->PathStroke(c, 0, t);
        d->AddCircleFilled(P(.5f, .5f), s * .13f, c);
        break;
    case Icon::Disk: box(.12f, .12f, .88f, .88f), box(.3f, .52f, .7f, .88f), line(.34f, .14f, .34f, .34f), line(.34f, .34f, .66f, .34f), line(.66f, .34f, .66f, .14f); break;
    case Icon::Link:
        line(.26f, .5f, .74f, .24f), line(.26f, .5f, .74f, .76f);
        for (ImVec2 q : {P(.24f, .5f), P(.76f, .22f), P(.76f, .78f)}) d->AddCircleFilled(q, s * .14f, c);
        break;
    case Icon::Drop:
        d->PathArcTo(P(.5f, .6f), s * .29f, -.5f, 3.64f, 24), d->PathLineTo(P(.5f, .08f)), d->PathStroke(c, ImDrawFlags_Closed, t);
        break;
    case Icon::Info:
        d->AddCircle(P(.5f, .5f), s * .41f, c, 28, t), d->AddCircleFilled(P(.5f, .31f), s * .055f, c), line(.5f, .45f, .5f, .72f);
        break;
    }
}
