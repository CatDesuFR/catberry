#include "tests.h"
#include "../src/theme.h"

#include <cmath>

static double light(uint32_t c) {
    double sum = 0;
    const double weight[3] = {.2126, .7152, .0722};
    for (int i = 0; i < 3; i++) {
        double v = (c >> (24 - 8 * i) & 255) / 255.;
        sum += weight[i] * (v <= .03928 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4));
    }
    return sum;
}
static double contrast(uint32_t a, uint32_t b) {
    double x = light(a), y = light(b);
    return (std::max(x, y) + .05) / (std::min(x, y) + .05);
}

void testTheme() {
    Theme t;
    std::string err;
    CHECK(loadTheme("/* hi */ :root { --accent: #ff0080; --card:#abc; --text : rgba(1, 2, 3, 0.5);\n --radius: 6px; --font-size: 20px; --wobble: 3; "
                    "--background-image: url(\"bg.png\"); }", t, err));
    CHECK(t.accent == 0xFF0080FF && t.card == 0xAABBCCFF && t.text == 0x01020380 && t.radius == 6 && t.fontSize == 20 && t.backgroundImage == "bg.png");
    CHECK(t.good == Theme{}.good);
    Theme same = t;
    for (const char *bad : {"", "body { color: red }", ":root { --accent: purple-ish; }", ":root { --radius: 900px; }", ":root { --accent: #ff0080;",
                            ":root { --background-image: url(../../secret.png); }", ":root { --background-image: url(https://e.com/x.png); }"}) {
        err.clear();
        CHECK(!loadTheme(bad, t, err) && !err.empty() && t.accent == same.accent && t.radius == same.radius);
    }
    CHECK(builtinThemes().size() >= 2);
    for (auto &b : builtinThemes()) {
        CHECK(loadThemeByName(b.id, t, err));
        for (uint32_t back : {t.background, t.card, t.sidebar})
            for (uint32_t front : {t.text, t.muted}) CHECK(contrast(front, back) >= 4.5);
        for (uint32_t front : {t.good, t.warning, t.bad}) CHECK(contrast(front, t.card) >= 4.5);
        CHECK(contrast(t.accentText, t.accent) >= 4.5);
    }
    CHECK(!loadThemeByName("nope", t, err) && !loadThemeByName("/none.css", t, err));
    TempDir tmp;
    fs::path f = fs::path(tmp.path()) / "my.css";
    writeFile(f, ":root { --accent: #112233; --background-image: url(bg.png); }");
    CHECK(loadThemeByName(f.string(), t, err) && t.accent == 0x112233FF && t.backgroundImage == (fs::path(tmp.path()) / "bg.png").string());
}
