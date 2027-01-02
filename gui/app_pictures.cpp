// Textures: the picture behind the window, and skies.
#include "state.h"

#include <algorithm>
#include <cmath>
#include <set>

void Texture::set(const Picture &p) {
    clear();
    if (p.w > 0 && p.h > 0) id = platformTexture(p.px.data(), p.w, p.h), w = p.w, h = p.h;
}
void Texture::clear() {
    if (id) platformFreeTexture(id);
    id = 0;
}

static Texture g_back;
static std::string g_backFile;
static float g_backBlur = -1;
static std::map<std::string, Cube> g_cubes;
static std::set<std::string> g_noCube;

// Three passes of a box come close to a round blur.
static void blur(Picture &p, int r) {
    if (r < 1) return;
    std::vector<unsigned char> out(p.px.size());
    for (int pass = 0; pass < 3; pass++)
        for (int way = 0; way < 2; way++) {
            const int lines = way ? p.w : p.h, n = way ? p.h : p.w;
            const size_t step = way ? size_t(p.w) * 4 : 4, next = way ? 4 : size_t(p.w) * 4;
            for (int l = 0; l < lines; l++)
                for (size_t c = 0; c < 4; c++) {
                    const size_t base = size_t(l) * next + c;
                    int sum = 0;
                    auto at = [&](int i) { return int(p.px[base + size_t(std::clamp(i, 0, n - 1)) * step]); };
                    for (int i = -r; i <= r; i++) sum += at(i);
                    for (int i = 0; i < n; i++) out[base + size_t(i) * step] = (unsigned char)(sum / (2 * r + 1)), sum += at(i + r + 1) - at(i - r);
                }
            p.px.swap(out);
        }
}

bool backdropBusy() { return g_theme.picture != g_backFile || (!g_theme.picture.empty() && g_theme.pictureBlur != g_backBlur); }
void backdrop() {
    if (backdropBusy() && !working("backdrop") && !ImGui::IsAnyItemActive()) {
        const std::string file = g_theme.picture;
        const float b = g_theme.pictureBlur;
        if (file.empty()) g_back.clear(), g_backFile.clear();
        else work("backdrop", [file, b](const Report &) -> Then {
            auto p = std::make_shared<Picture>();
            std::string why;
            try {
                *p = smaller(readPicture(path8(file)), b > 0 ? 960 : 2560);
                blur(*p, int(b * float(std::max(p->w, p->h)) / 1920));
            } catch (const std::exception &e) { why = e.what(); }
            return [=] {
                g_back.set(*p), g_backFile = file, g_backBlur = b;
                if (!why.empty()) toast("The picture behind Olive: " + why, true);
            };
        });
    }
    if (!g_back.id || g_theme.picture.empty()) return;
    const ImVec2 o = ImGui::GetWindowPos(), v = ImGui::GetWindowSize();
    const float win = v.x / std::max(1.f, v.y), pic = float(g_back.w) / float(g_back.h);
    const float cw = pic > win ? win / pic : 1, ch = pic > win ? 1 : pic / win;
    auto *d = ImGui::GetWindowDrawList();
    d->AddImage(g_back.id, o, {o.x + v.x, o.y + v.y}, {(1 - cw) / 2, (1 - ch) / 2}, {(1 + cw) / 2, (1 + ch) / 2});
    d->AddRectFilled(o, {o.x + v.x, o.y + v.y}, col(g_theme.background | 255, 1 - g_theme.pictureStrength));
}

const Cube *skyCube(const std::string &id) {
    auto it = g_cubes.find(id);
    if (it != g_cubes.end()) return &it->second;
    if (g_noCube.count(id) || working("sky")) return nullptr;
    fs::path folder;
    bool drawn = false;
    for (auto &d : drawnSkies()) drawn |= "olive." + std::string(d.id) == id;
    if (const Mod *m = g.packs.find(id)) folder = m->dir / path8(m->sky);
    else if (!drawn) return nullptr;
    work("sky", [=](const Report &) -> Then {
        auto c = std::make_shared<Cube>();
        bool ok = true;
        try { *c = folder.empty() ? drawSky(id.substr(6), 640) : loadSky(folder).small(640); } catch (const std::exception &) { ok = false; }
        return [=] { if (ok) g_cubes[id] = *c; else g_noCube.insert(id); };
    });
    return nullptr;
}
void forgetSky(const std::string &id) { g_cubes.erase(id), g_noCube.erase(id); }

void freePages();
void freePictures() {
    g_back.clear();
    freePages();
}
