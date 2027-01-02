// Tests of everything without the window. core_test <work folder>
#include "../src/engine.h"
#include "../src/needs.h"
#include "../src/picture.h"
#include "../src/share.h"
#include "../src/sha256.h"
#include "../src/sound.h"
#include "../src/saves.h"
#include "../src/zip.h"

#include <cmath>
#include <iostream>

static int g_bad = 0, g_ok = 0;
#define CHECK(x) ((x) ? void(g_ok++) : (void)(g_bad++, std::cerr << "FAILED " << __LINE__ << ": " #x "\n"))
template <class F> static std::string refused(F f) {
    try { f(); } catch (const Fail &e) { return e.what(); }
    return "";
}
#define REFUSED(...) CHECK(!refused([&] { __VA_ARGS__; }).empty())

static fs::path W;

static void basics() {
    CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256Hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    for (size_t n : {55, 56, 63, 64, 65, 119, 120}) {
        Sha256 s;
        const std::string d(n, 'x');
        for (char c : d) s.add(&c, 1);
        CHECK(s.hex() == sha256Hex(d));
    }
    const fs::path f = W / path8("Ünï") / "a.txt";
    writeWhole(f, "one"), writeWhole(f, "two");
    CHECK(readOrEmpty(f) == "two" && sha256File(f) == sha256Hex("two") && filesIn(W / path8("Ünï")).size() == 1);
    CHECK(isUtf8("Ünï") && !isUtf8("\xff") && !isUtf8("\xc3") && !isUtf8("\xed\xa0\x80") && isUtf8("\xf0\x9f\x98\x80"));
    {
        ZipOut z(W / "t.zip");
        z.add("a/ü.txt", "hello"), z.add("empty", ""), z.finish();
    }
    Zip z(W / "t.zip");
    std::string d;
    CHECK(z.ok() && z.entries().size() == 2 && z.read("a/ü.txt", d) && d == "hello" && z.read("empty", d) && d.empty());
    std::string raw = readOrEmpty(W / "t.zip");
    raw[raw.find("hello")] = 'H';
    writeWhole(W / "bad.zip", raw);
    CHECK(!Zip(W / "bad.zip").read("a/ü.txt", d));
    writeWhole(W / "cut.zip", raw.substr(0, raw.size() / 2));
    CHECK(!Zip(W / "cut.zip").ok());
}

static void settings(const Paths &p) {
    const auto &l = settingsList();
    CHECK(l.options.size() > 150 && l.binds.size() > 50 && l.pad.size() > 40 && !l.find("graphics_preset"));
    const fs::path ini = p.data / "00000000" / "settings.ini";
    const std::string was = "\xEF\xBB\xBF; mine\r\n[picture]\r\nlod_scale = 1.5 ; note\r\nmotion_blur = on\r\nother = \"a;b\"\r\n\r\n[sound]\r\nx = 1\r\n";
    writeWhole(ini, was);
    {
        GameSettings s(p, "00000000");
        CHECK(s.get(*l.find("object_detail_distance")) == "1.5" && !s.changed());
        s.set(*l.find("object_detail_distance"), "2");
        s.set(*l.find("motion_blur"), "");
        s.set(*l.find("film_grain"), "off");
        s.set(*l.find("sensitivity"), l.find("sensitivity")->values.back().first);
        CHECK(s.changed());
        s.save();
        CHECK(!s.changed());
    }
    CHECK(readOrEmpty(ini) == "\xEF\xBB\xBF; mine\r\n[picture]\r\nlod_scale = 2 ; note\r\nmotion_blur = default\r\nother = \"a;b\"\r\nfilm_grain = off\r\n\r\n[sound]\r\nx = 1\r\n");
    writeWhole(ini, "\xff\xfe");
    REFUSED(GameSettings(p, "00000000"));
    fs::remove(ini);
    GameSettings s(p, "00000000");
    s.set(*l.find("film_grain"), "off");
    s.save();
    CHECK(startsWith(readOrEmpty(ini), "; Written by Olive before the first start.\n\n[picture]\nfilm_grain = off\n"));

    // keys
    const Bind *forward = nullptr, *back = nullptr;
    for (auto &b : l.binds) { if (b.label == "Move forward") forward = &b; if (b.label == "Move backward") back = &b; }
    CHECK(forward && back);
    if (!forward || !back) return;
    CHECK(s.get(*forward) == "W" && s.get(*back) == "S" && s.usual(*forward));
    s.set(*forward, "up");
    CHECK(s.get(*forward) == "Up" && s.get(*back) == "S" && !s.usual(*forward));
    s.save();
    CHECK(readOrEmpty(p.controls()).find("input_move_ud = S, -Up") != std::string::npos);
    s.set(*forward, "W");
    CHECK(s.usual(*forward));
    REFUSED(s.set(*forward, "Banana"));
    s.set(*back, "none");
    CHECK(s.get(*back) == "none" && s.get(*forward) == "W");
    const PadKey &k = l.pad[0];
    s.setProfile("classic");
    s.set(k, "F8");
    CHECK(s.profile() == "custom" && s.get(k) == "F8" && s.get(l.pad[5]) == (l.pad[5].classic.empty() ? "none" : l.pad[5].classic));
    const Values all = s.all();
    CHECK(all.at("key:" + k.key) == "F8" && all.at("film_grain") == "off");
    s.resetKeys();
    CHECK(s.profile() == "modern" && s.usual(*back));
    CHECK(s.put(all, true) == 0 && s.all() == all);
    CHECK(s.put({{"film_grain", "perhaps"}, {"nothing", "1"}, {"key:" + k.key, "A\nrm"}, {"motion_blur", "off"}}, false) == 3);
    CHECK(s.get(*l.find("film_grain")) == "off" && s.get(*l.find("motion_blur")) == "off");
    for (auto maker : {Maker::Nvidia, Maker::Amd, Maker::Intel, Maker::Unknown})
        for (auto &preset : presets()) CHECK(s.put(presetValues(preset.id, {maker, "", 6000}), false) == 0);
    // names only the engine's files use, and keys Olive does not know
    writeWhole(p.controls(), "input_jump = LMB\ninput_attack = Mouse1, LeftCtrl\ninput_duck = 0x92\n# mine\n");
    {
        GameSettings a(p, "00000000");
        const Values before = a.all();
        a.put(before, true, true);
        CHECK(a.all() == before && before.size() >= 2);
        a.save();
        const std::string now = readOrEmpty(p.controls());
        CHECK(now.find("LMB") != std::string::npos && now.find("LeftCtrl") != std::string::npos && now.find("0x92") != std::string::npos && now.find("# mine") != std::string::npos);
        CHECK(!a.outside());
        writeWhole(p.controls(), now + "# more\n");
        CHECK(a.outside());
    }
    CHECK(checkKeys("lmb, Escape, PgUp") == "Mouse1, Esc, PageUp");
    fs::remove(p.controls());
}

static std::string manifest(const std::string &id, const std::string &more = "") { return "{\"format\":1,\"id\":\"" + id + "\",\"name\":\"" + id + "\",\"version\":\"1.2\"" + more + "}"; }
static void pack(const fs::path &file, const std::vector<std::pair<std::string, std::string>> &files) {
    ZipOut z(file);
    for (auto &f : files) z.add(f.first, f.second);
    z.finish();
}

static void mods(const Paths &p) {
    for (const char *id : {"ab", "a.b.c", "A.b", "../x.y", "a.", "con.x", "a b.c", "-a.b"}) CHECK(!goodId(id));
    for (const char *path : {"../x", "/x", "a//b", "a/./b", "c:/x", "nul", "a/con.txt", "x.", "a\nb"}) CHECK(innerPath(path).empty());
    CHECK(innerPath("a\\b/") == "a/b");
    for (const char *text_ : {"", "[]", "{\"format\":2}", "{\"format\":1,\"id\":\"a.b\",\"name\":\" \",\"version\":\"1\"}"}) REFUSED(readManifest(text_));
    REFUSED(readManifest(manifest("a.b", ",\"files\":\"../x\"")));
    REFUSED(readManifest(manifest("a.b", ",\"settings\":{\"n\":{\"type\":\"int\",\"default\":9,\"max\":5}}")));

    pack(W / "one.larpmod", {{"One/mod.json", manifest("a.one", ",\"files\":\"files\",\"settings\":{\"n\":{\"type\":\"int\",\"default\":3,\"max\":5},\"f\":{\"type\":\"float\",\"default\":1}}")}, {"One/files/X.ytd", "1"}});
    pack(W / "two.larpmod", {{"mod.json", manifest("a.two", ",\"files\":\"files\",\"dependencies\":{\"a.one\":\">=1.0\"}")}, {"files/x.ytd", "2"}});
    pack(W / "evil.larpmod", {{"mod.json", manifest("a.evil")}, {"../../evil", "x"}});
    pack(W / "twice.larpmod", {{"mod.json", manifest("a.twice")}, {"A", "x"}, {"a", "x"}});
    CHECK(installPack(W / "one.larpmod", p.packs()).id == "a.one");
    installPack(W / "two.larpmod", p.packs());
    installPack(W / "two.larpmod", p.packs());  // again: an update
    REFUSED(installPack(W / "evil.larpmod", p.packs()));
    REFUSED(installPack(W / "twice.larpmod", p.packs()));
    REFUSED(installPack(W / "nothing.larpmod", p.packs()));
    fs::create_directories(p.packs() / "wrong-name");
    writeWhole(p.packs() / "wrong-name" / "mod.json", manifest("a.b"));
    Packs packs = scanPacks(p.packs());
    CHECK(packs.mods.size() == 2 && packs.broken.size() == 1);
    int hidden = 0;
    for (auto &e : fs::directory_iterator(p.packs())) hidden += startsWith(text(e.path().filename()), ".");
    CHECK(hidden == 0);

    writeWhole(p.state(), "{\"on\":[\"a.two\"],\"future\":{\"x\":1},\"autosave\":{\"on\":true,\"minutes\":7}}");
    State s(p.state());
    CHECK(s.on("a.two") && s.autosave() && s.autosaveMinutes() == 7 && resolve(packs.mods, s).problems.at("a.two").find("is off") != std::string::npos);
    s.turn("a.one", true);
    const Resolved r = resolve(packs.mods, s);
    CHECK(r.problems.empty() && r.order == (std::vector<std::string>{"a.one", "a.two"}));
    const auto c = conflicts(packs.mods, r.order);
    CHECK(c.size() == 1 && c[0].first == "file x.ytd" && c[0].second.back() == "a.two");
    const Mod &one = *packs.find("a.one");
    for (auto &x : one.settings) if (x.key == "n") { s.setValue(one, x, 9); CHECK(s.value(one, x) == 3); s.setValue(one, x, 5); CHECK(s.value(one, x) == 5); }
    Look look;
    look.turn = 90, look.tint = {255, 200, 100}, look.menu["accent"] = {1, 2, 3}, look.contrast = 1.2f;
    s.setLook(look);
    CHECK(s.look() == look);
    s.save();
    const Json j = Json::parse(readOrEmpty(p.state()));
    CHECK(j["future"]["x"] == 1 && j["sky_look"]["turn"] == 90.0 && j["game_look"]["menu_accent"][2] == 3 && j["game_look"]["menu_text"].is_null());
    s.forget("a.one");
    CHECK(!s.on("a.one"));
    writeWhole(W / "damaged.json", "{\"on\":");
    REFUSED(State(W / "damaged.json"));
    writeWhole(W / "odd.json", "{\"on\":5}");
    REFUSED(State(W / "odd.json"));
    packFolder(p.packs() / "a.one", W / "again.larpmod");
    CHECK(inspectPack(W / "again.larpmod").id == "a.one");
    s.forget("a.two"), s.save();
    removePack(p.packs(), "a.two"), removePack(p.packs(), "wrong-name");
    REFUSED(removePack(p.packs(), "../data"));
    CHECK(scanPacks(p.packs()).mods.size() == 1);
    REFUSED(readManifest("{\"format\":1,\"settings\":" + std::string(400000, '[') + "}"));
    REFUSED(readManifest(R"({"format":1,"id":"a.b","name":"B","version":"1.0.0","settings":{"x":{"type":"float","default":1,"min":-1e39,"max":1e39}}})"));
    writeWhole(W / "odd.json", R"({"autosave":{"on":1},"values":{"a.b":3},"sky_look":4})");
    State odd(W / "odd.json");
    CHECK(!odd.autosave());
    Look turned;
    turned.turn = 5, odd.setLook(turned);
    CHECK(odd.look().turn == 5);
}

static void skies(const Paths &p) {
    for (auto &[name, face] : {std::pair<const char *, int>{"sky512_ft.png", 0}, {"galaxyft.jpg", 0}, {"posx.hdr", 3}, {"My Left.png", 2}, {"a/b/UP.PNG", 4}, {"bottom.png", 5}, {"cat.png", -1}})
        CHECK(faceOf(name) == face);
    const Cube sky = drawSky("golden-hour", 128);
    CHECK(sky.size() == 128 && drawnSkies().size() == 5);
    createPack(p.packs(), {{"format", 1}, {"id", "my.sun"}, {"name", "Sun"}, {"version", "1.0.0"}, {"sky", "sky"}}, sky.files());
    const Cube back = loadSky(p.packs() / "my.sun" / "sky");
    CHECK(back.faces[3].px == sky.faces[3].px);
    // Roblox's way round: sides swapped, top and bottom turned. Put right by the seams.
    Picture land{512, 256, {}};
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 512; x++) for (int c : {x < 256 ? x : 511 - x, y, (x + 128) % 512 < 256 ? (x + 128) % 512 : 511 - (x + 128) % 512, 255}) land.px.push_back((unsigned char)c);
    writeWhole(W / "land.png", png(land));
    const Cube whole = importSky({W / "land.png"});
    Cube odd = whole;
    std::swap(odd.faces[Cube::Left], odd.faces[Cube::Right]);
    odd.turn(Cube::Up, 1), odd.turn(Cube::Down, 3);
    {
        ZipOut z(W / "roblox.zip");
        const char *names[] = {"ft", "bk", "lf", "rt", "up", "dn"};
        for (size_t f = 0; f < 6; f++) z.add(std::string("textures/sky512_") + names[f] + ".tex", png(odd.faces[f]));
        z.finish();
    }
    const Cube right = importSky({W / "roblox.zip"});
    for (size_t f = 0; f < 6; f++) CHECK(right.faces[f].px == whole.faces[f].px);
    Picture wide{256, 128, std::vector<unsigned char>(256 * 128 * 4, 200)};
    writeWhole(W / "wide.png", png(wide));
    const Cube even = importSky({W / "wide.png"});
    CHECK(even.size() == 64 && even.faces[4].at(5, 5)[0] == 200);
    writeWhole(W / "odd.png", png(resized(wide, 100, 90)));
    REFUSED(importSky({W / "odd.png"}));
    writeWhole(W / "no.png", "nothing");
    REFUSED(importSky({W / "no.png"}));
    REFUSED(importSky({W / "wide.png", W / "odd.png"}));
    const Picture seen = sky.view(80, 50, 0, 0.1f, 1.4f, 1, {255, 255, 255});
    CHECK(seen.at(40, 20)[0] > seen.at(40, 20)[2]);  // the sun is in front
    {   // six huge pictures in a small file
        Picture big{9000, 9000, std::vector<unsigned char>(size_t(9000) * 9000 * 4)};
        const std::string data = png(big);
        ZipOut z(W / "huge.zip");
        for (const char *n : {"front", "back", "left", "right", "up", "down"}) z.add(std::string(n) + ".png", data);
        z.finish();
        REFUSED(importSky({W / "huge.zip"}));
    }
}

static void sounds() {
    int c, r;
    CHECK(soundId("0123456789abcdef-2-48000", c, r) && c == 2 && r == 48000);
    for (const char *id : {"0123456789abcdeF-2-48000", "0123456789abcdef-3-48000", "0123456789abcdef-2-4800", "0123456789abcdef-2-48000-1", "../x"}) CHECK(!soundId(id, c, r));
    Sound s{1, 22050, {}};
    for (int i = 0; i < 22050; i++) s.samples.push_back(int16_t(9000 * std::sin(i * 0.1)));
    writeWhole(W / "s.wav", wav(s));
    const Sound t = readSound(W / "s.wav");
    CHECK(t.samples == s.samples && t.rate == 22050 && t.channels == 1);
    const Sound u = converted(t, 2, 48000);
    CHECK(u.channels == 2 && std::fabs(u.seconds() - 1) < 0.01f);
    REFUSED(readSound(W / "no.png"));
    writeWhole(W / "mods2" / "sounds-heard.json", "[{\"id\":\"0123456789abcdef-1-22050\",\"count\":2,\"last_ms\":5,\"seconds\":1.5},{\"id\":\"../../x\",\"count\":1},7,{\"id\":\"1123456789abcdef-1-22050\",\"count\":1,\"last_ms\":9,\"seconds\":0.5}]");
    const auto heard = heardSounds(W / "mods2");
    CHECK(heard.size() == 2 && heard[0].times == 1);
}

static void saves(const Paths &p) {
    REFUSED(copySaves(p, "12345678"));
    writeWhole(p.data / "12345678" / "saves" / "u" / "1.sav", "first");
    writeWhole(p.data / "12345678" / "settings.ini", "x = 1\n");
    const fs::path copy = copySaves(p, "12345678");
    writeWhole(p.data / "12345678" / "saves" / "u" / "1.sav", "second");
    writeWhole(p.data / "12345678" / "saves" / "new.sav", "n");
    REFUSED(restoreSaves(p, "00000000", copy));
    REFUSED(restoreSaves(p, "12345678", W / "evil.larpmod"));
    CHECK(readOrEmpty(p.data / "12345678" / "saves" / "u" / "1.sav") == "second");
    restoreSaves(p, "12345678", copy);
    CHECK(readOrEmpty(p.data / "12345678" / "saves" / "u" / "1.sav") == "first" && !fs::exists(p.data / "12345678" / "saves" / "new.sav"));
    CHECK(readOrEmpty(p.data / "12345678" / "settings.ini") == "x = 1\n" && saveCopies(p).size() == 2);
    std::string d;
    for (auto &c : saveCopies(p)) if (c.by == "before putting back") CHECK(Zip(c.file).read("12345678/saves/new.sav", d) && d == "n");
}

static void themes() {
    for (auto &b : builtinThemes()) {
        const Theme t = readTheme(b.css, {});
        if (!(contrast(t.accentText, t.accent) >= 4.5f && contrast(t.muted, t.card) >= 4.5f)) std::cerr << b.id << " " << contrast(t.accentText, t.accent) << " " << contrast(t.muted, t.card) << "\n";
        CHECK(contrast(t.text, t.background) >= 7 && contrast(t.text, t.card) >= 7 && contrast(t.muted, t.card) >= 4.5f && contrast(t.accentText, t.accent) >= 4.5f);
        for (auto c : {t.good, t.warning, t.bad}) CHECK(contrast(c, t.card) >= 4.5f);
        CHECK(readTheme(writeTheme(t, "x"), {}) == t);
    }
    const Theme old = readTheme("/* x */ :root { --pink: #ff5fa8; --accent: var(--pink); --on-accent: #000; --accent-text: #123456; --surface: #222; --danger: rgb(1, 2, 3); --spacing: 6px; --close-hover: whatever } .card { x: y }", {});
    CHECK(old.accent == 0xFF5FA8FF && old.accentText == 0x000000FF && old.card == 0x222222FF && old.bad == 0x010203FF);
    for (const char *css : {"", ":root {", ":root { --text: blue; }", ":root { --radius: 900px; }", ":root { --background-image: url(../x.png); }", ":root { --background-image: url(\"/etc/passwd\"); }", ":root { --text: var(--text); }"})
        REFUSED(readTheme(css, {}));
    writeWhole(W / "bg.png", png({2, 2, std::vector<unsigned char>(16, 9)}));
    Theme t;
    t.picture = text(W / "bg.png"), t.spacing = 1.25f;
    const fs::path file = saveTheme(W / "themes", t, "My \"Ünï\" theme");
    const auto own = ownThemes(W / "themes");
    CHECK(own.size() == 1 && own[0].title == "My Ünï theme");
    const Theme again = readTheme(readOrEmpty(file), W / "themes");
    CHECK(again.spacing == 1.25f && fs::exists(path8(again.picture)) && path8(again.picture).parent_path() == W / "themes");
    REFUSED(saveTheme(W / "themes", t, " \" "));
    // any name of a picture, rounding, and an original that goes away
    Paths p;
    p.own = W / "own-look";
    for (const char *name : {"Shot 12_30;x.png", "a(b)'c.png", "ü {x}.PNG", ".hidden.png"}) {
        Config c;
        c.theme.accent = 0x010203FF, c.theme.panels = 0.998f, c.theme.picture = text(W / path8(name));
        writeWhole(path8(c.theme.picture), readOrEmpty(W / "bg.png"));
        c = saveConfig(p, c);
        fs::remove(W / path8(name));
        c.width = 900, c = saveConfig(p, c);
        const Config d = loadConfig(p);
        CHECK(d.note.empty() && d.theme.accent == 0x010203FF && d.theme.panels == 1 && readOrEmpty(path8(d.theme.picture)) == readOrEmpty(W / "bg.png"));
        Setup s;
        s.name = "x", s.theme = writeTheme(c.theme, "Slot");
        const std::string id = keepSlot(p, s, c.theme);
        std::string skipped;
        CHECK(!readTheme(slots(p)[0].setup.theme, p.own / "slots" / id, &skipped).picture.empty() && skipped.empty());
        deleteSlot(p, id);
    }
    std::string skipped;
    CHECK(readTheme(":root { --accent: #010203; --radius: many; }", {}, &skipped).accent == 0x010203FF && skipped == "--radius");
    CHECK(cut("aü", 2) == "a" && cut("aü", 3) == "aü");
}

static void slotsAndShare(const Paths &p) {
    Config c;
    c.game = "/secret/Games/Mine", c.theme.accent = 0x112233FF, c.start.seriesS = true, c.layout.side = "right";
    c.theme.picture = text(W / "bg.png");
    saveConfig(p, c);
    Config d = loadConfig(p);
    CHECK(d.game == c.game && d.theme.accent == c.theme.accent && d.start.seriesS && d.layout == c.layout && fs::exists(path8(d.theme.picture)));
    CHECK(words("-a 'b c' \"\"") == (std::vector<std::string>{"-a", "b c", ""}));
    REFUSED(words("'x"));

    fs::remove(p.data / "00000000" / "settings.ini"), fs::remove(p.controls());
    writeWhole(p.mods() / "p.png", png({8, 8, std::vector<unsigned char>(256, 77)}));
    GameSettings s(p, "00000000");
    State st(p.state());
    const auto &l = settingsList();
    s.set(*l.find("film_grain"), "off");
    s.set(*l.find("resolution"), "1920x1080");
    s.set(l.pad[0], "F8");
    st.setSky("my.sun");
    Look look;
    look.saturation = 0, look.pointer = "p.png", look.pointerAt = {1, 2};
    st.setLook(look);
    Setup now = currentSetup(d, s, st);
    now.name = "Night / drive";
    const std::string id = keepSlot(p, now, d.theme);
    CHECK(slots(p).size() == 1 && slots(p)[0].setup.settings == s.all());

    // as text
    const std::string shared = shareText(now, {});
    CHECK(startsWith(shared, "olive:") && shared.size() < 5000);
    Config c2;
    fs::create_directories(W / "other");
    Paths q = p;
    q.engine = W / "other", q.data = W / "other" / "data", q.own = W / "other" / "own";
    GameSettings s2(q, "00000000");
    State st2(q.state());
    Incoming in = readShared(shared.substr(0, 40) + "\n " + shared.substr(40), {}, currentSetup(c2, s2, st2), c2);
    std::string listed;
    for (auto &x : in.changes) listed += x.id + " ";
    CHECK(listed.find("film_grain") != std::string::npos && listed.find("game_look") != std::string::npos && listed.find("theme") != std::string::npos && listed.find("resolution") == std::string::npos && listed.find("pointer") == std::string::npos);
    CHECK(in.data.dump().find("secret") == std::string::npos);
    for (auto &x : in.changes) if (x.id == "film_grain") x.take = false;
    takeShared(in, q, c2, s2, st2);
    CHECK(s2.get(*l.find("film_grain")).empty() && s2.get(l.pad[0]) == "F8" && c2.theme.accent == 0x112233FF && c2.layout.side == "right" && st2.look().saturation == 0 && st2.look().pointer.empty());
    for (const std::string &bad : {std::string("hello"), std::string("olive:"), std::string("olive:AAAA"), shared.substr(0, shared.size() / 2), "olive:" + std::string(300000, 'A')})
        REFUSED(readShared(bad, {}, now, c2));

    // as a file, with the sky, a sound and pictures
    Sound one{1, 22050, std::vector<int16_t>(500, 5)};
    createPack(p.packs(), {{"format", 1}, {"id", "my.sounds"}, {"name", "Mine"}, {"version", "1.0.0"}, {"sounds", "sounds"}}, {{"sounds/0123456789abcdef-1-22050.wav", wav(one)}});
    st.turn("my.sounds", true);
    now = currentSetup(d, s, st);
    ShareParts all;
    all.sky = all.sounds = true;
    shareFile(W / "x.olive-preset", now, d.theme, p, scanPacks(p.packs()), all);
    CHECK(readOrEmpty(W / "x.olive-preset").find("secret") == std::string::npos);
    in = readShared("", W / "x.olive-preset", currentSetup(c2, s2, st2), c2);
    takeShared(in, q, c2, s2, st2);
    CHECK(startsWith(st2.sky(), "shared.sun-") && st2.choices().dump().find("shared.sounds-") != std::string::npos && st2.look().pointerAt[1] == 2 && fs::exists(q.mods() / st2.look().pointer) && fs::exists(path8(c2.theme.picture)));
    CHECK(loadSky(q.packs() / path8(st2.sky()) / "sky").faces[0].px == loadSky(p.packs() / "my.sun" / "sky").faces[0].px);
    CHECK(s2.get(*l.find("film_grain")) == "off");
    REFUSED(readShared("", W / "t.zip", now, c2));
    {   // a second preset leaves what the first one brought
        const std::string sky1 = st2.sky(), pointer1 = readOrEmpty(q.mods() / st2.look().pointer), face1 = readOrEmpty(q.packs() / path8(sky1) / "sky" / "front.png");
        const fs::path pic1 = path8(c2.theme.picture), point1 = q.mods() / st2.look().pointer;
        const std::string bg1 = readOrEmpty(pic1);
        writeWhole(W / "bg3.png", png({2, 2, std::vector<unsigned char>(16, 99)}));
        writeWhole(p.mods() / "p.png", png({8, 8, std::vector<unsigned char>(256, 11)}));
        createPack(p.packs(), {{"format", 1}, {"id", "my.sun"}, {"name", scanPacks(p.packs()).find("my.sun")->name}, {"version", "1.0.0"}, {"sky", "sky"}}, drawSky("pink-dusk", 64).files());
        Theme other = d.theme;
        other.picture = text(W / "bg3.png");
        shareFile(W / "y.olive-preset", now, other, p, scanPacks(p.packs()), all);
        takeShared(readShared("", W / "y.olive-preset", currentSetup(c2, s2, st2), c2), q, c2, s2, st2);
        CHECK(st2.sky() != sky1 && readOrEmpty(q.packs() / path8(sky1) / "sky" / "front.png") == face1 && readOrEmpty(pic1) == bg1 && readOrEmpty(point1) == pointer1 && path8(c2.theme.picture) != pic1);
    }
    {   // a slot that is damaged is listed and refused
        writeWhole(q.own / "slots" / "bad" / "slot.json", "{");
        CHECK(slots(q).size() == 1 && slots(q)[0].damaged);
        REFUSED(useSlot(q, "bad", c2, s2, st2, scanPacks(q.packs())));
    }

    // back to the slot
    s.set(*l.find("film_grain"), "on"), s.set(*l.find("vignette"), "off"), s.resetKeys(), st.setSky(""), st.setLook({});
    d.theme = Theme(), d.start.seriesS = false;
    removePack(p.packs(), "my.sounds");
    const auto gone = useSlot(p, id, d, s, st, scanPacks(p.packs()));
    CHECK(gone.empty() && s.get(*l.find("film_grain")) == "off" && s.get(*l.find("vignette")).empty() && s.get(l.pad[0]) == "F8" && st.sky() == "my.sun" && st.look().pointer == "p.png" && d.theme.accent == 0x112233FF && d.start.seriesS && d.slot == id);
    CHECK(st.autosave());  // not a part of a slot
    removePack(p.packs(), "my.sun");
    CHECK(useSlot(p, id, d, s, st, scanPacks(p.packs())) == (std::vector<std::string>{"my.sun"}) && st.sky().empty());
    renameSlot(p, id, "Day");
    const std::string two = copySlot(p, id);
    CHECK(slots(p).size() == 2 && two != id);
    writeWhole(p.own / "slots" / path8(two) / "slot.json", "{");
    REFUSED(useSlot(p, two, d, s, st, {}));
    CHECK(slots(p).size() == 2);
    deleteSlot(p, two);
    REFUSED(deleteSlot(p, "../slots"));
    CHECK(slots(p).size() == 1);
    writeWhole(p.own / "config.json", "{");
    REFUSED(loadConfig(p));
    fs::remove(p.own / "config.json");
}

static void games() {
    const fs::path g = W / "drive" / "XboxGames" / path8("Gräme & Co") / "Content";
    REFUSED(readGame(g));
    writeWhole(g / "Game_Scarlett_Master.exe", "MZ");
    writeWhole(g / "AppxManifest.xml", "<Package><Identity Name=\"a\" Version=\"1.2.3.0\"/><Properties><DisplayName>Gräme &amp; Co</DisplayName></Properties></Package>");
    writeWhole(g / "MicrosoftGame.config", "<Game><TitleId>7B1f2A</TitleId></Game>");
    for (const fs::path &d : {g, g.parent_path()}) {
        const Game x = readGame(d);
        CHECK(x.title == "Gräme & Co" && x.version == "1.2.3.0" && x.id == "007B1F2A");
    }
    const auto found = findGamesUnder({W / "drive" / "XboxGames", W / "none"});
    CHECK(found.size() == 1 && found[0].dir.filename() == "Content");
    fs::create_directories(W / "empty game");
    writeWhole(W / "empty game" / "game_scarlett_master.exe", "MZ");
    CHECK(readGame(W / "empty game").id == "00000000" && readGame(W / "empty game").title == "empty game");
}

static void engines(const Paths &p) {
    auto zipFor = [](const fs::path &file, const std::string &version, std::vector<std::pair<std::string, std::string>> files, bool lie = false) {
        Json info = {{"format", 1}, {"version", version}, {"files", Json::object()}};
        ZipOut z(file);
        for (auto &f : files) info["files"][f.first] = {{"size", f.second.size()}, {"sha256", sha256Hex(lie ? "x" : f.second)}}, z.add(f.first, f.second);
        z.add("engine.json", info.dump());
        z.finish();
    };
    Paths e = p;
    e.engine = W / path8("Engine Ünï");
    // A folder of an older Olive: what the player made stays.
    writeWhole(e.engine / "bin" / "larp.exe", "old"), writeWhole(e.engine / "options.ini", "mine"), writeWhole(e.engine / "mods" / "state.json", "{}");
    writeWhole(e.engine / "bin" / "shader-replace" / "old.dxil", "o"), writeWhole(e.engine / "save-backups" / "a.zip", "s");
    CHECK(engineVersion(e) == "other");
    zipFor(W / "e1.zip", "1.0.0", {{"bin/larp.exe", "new"}, {"bin/shader-replace/n.dxil", "n"}, {"linux/run.sh", "#!/bin/sh\n"}, {"gone.txt", "1"}});
    installEngineFrom(e, W / "e1.zip", {});
    CHECK(engineReady(e) && readOrEmpty(e.engine / "bin" / "larp.exe") == "new" && readOrEmpty(e.engine / "options.ini") == "mine" && fs::exists(e.engine / "save-backups" / "a.zip") && !fs::exists(e.engine / "bin" / "shader-replace" / "old.dxil"));
    CHECK(checkEngine(e, {}).empty());
    zipFor(W / "e2.zip", "1.0.0", {{"bin/larp.exe", "newer"}});
    installEngineFrom(e, W / "e2.zip", {});
    CHECK(!fs::exists(e.engine / "gone.txt") && !fs::exists(e.engine / ".olive-new"));
    writeWhole(e.engine / "bin" / "larp.exe", "broken");
    CHECK(checkEngine(e, {}) == std::vector<std::string>{"bin/larp.exe"});
    zipFor(W / "e3.zip", "1.0.0", {{"bin/larp.exe", "x1"}}, true);
    REFUSED(installEngineFrom(e, W / "e3.zip", {}));
    zipFor(W / "e4.zip", "1.0.0", {{"../evil", "x"}});
    REFUSED(installEngineFrom(e, W / "e4.zip", {}));
    REFUSED(installEngineFrom(e, W / "t.zip", {}));
    CHECK(readOrEmpty(e.engine / "bin" / "larp.exe") == "broken" && !fs::exists(W / "evil"));
    Report stop;
    stop.stopped = [] { return true; };
    REFUSED(installEngineFrom(e, W / "e1.zip", stop));
    writeWhole(e.engine / ".olive-installing", "1");
    CHECK(engineVersion(e) == "damaged");
    for (auto &m : makerFiles()) CHECK(!licenceText(m.licence).empty() && !has(e, m));
    Card amd;
    amd.maker = Maker::Amd;
    CHECK(wanted(makerFiles()[1], amd) && !wanted(makerFiles()[0], amd));
    const Needs n = readNeeds("larp Linux setup check\n  proton:      /x/GE\n  umu-run:     MISSING\n  prefix init: no\n");
#ifndef _WIN32
    CHECK(n.proton == "/x/GE" && !n.umu && !n.ready() && n.downloads() == 430080);
#endif
    (void)n;
}

static void downloads() {  // against the server that tests/test.sh starts
    if (envText("OLIVE_TEST_URL").empty()) return;
    const std::string data = readOrEmpty(W / "www" / "big.bin");
    const Remote right{"https://x/big.bin", sha256Hex(data), data.size()};
    const fs::path to = W / path8("dl ü") / "big.bin";
    Report r;
    uint64_t most = 0;
    r.progress = [&](uint64_t n, uint64_t) { most = std::max(most, n); };
    download(right, to, r);
    CHECK(readOrEmpty(to) == data && most == data.size());
    fs::remove(to);
    // what an earlier try left is continued, a wrong part is thrown away
    fs::path part = to;
    part += "." + right.sha256.substr(0, 8) + ".part";
    writeWhole(part, data.substr(0, data.size() / 2));
    download(right, to, r);
    CHECK(readOrEmpty(to) == data);
    fs::remove(to), writeWhole(part, std::string(data.size() / 2, 'x'));
    REFUSED(download(right, to, r));
    CHECK(!fs::exists(to) && !fs::exists(part));
    REFUSED(download({"https://x/big.bin", sha256Hex("other"), data.size()}, to, r));
    REFUSED(download({"https://x/missing.bin", sha256Hex("other"), 5}, to, r));
    REFUSED(download({"https://x/big.bin", right.sha256, 100}, to, r));  // larger than it says
    CHECK(!fs::exists(to));
    // cut off in the middle, then continued
    const Remote cut{"https://x/cut.bin", right.sha256, right.size};
    REFUSED(download(cut, W / "cut.bin", r));
    CHECK(fs::exists(W / path8("cut.bin." + right.sha256.substr(0, 8) + ".part")) && !fs::exists(W / "cut.bin"));
    download(cut, W / "cut.bin", r);
    CHECK(readOrEmpty(W / "cut.bin") == data);
    r.stopped = [] { return true; };
    REFUSED(download({"https://x/slow.bin", right.sha256, right.size}, W / "slow.bin", r));
}

static void programs() {
#ifndef _WIN32
    std::string out;
    Start s;
    s.argv = {"sh", "-c", "echo \"$A|$LARP_X|$1|$PWD\"; echo two >&2", "sh", "a 'b\" c"};
    s.set = {{"A", "1 2"}}, s.unsetPrefixes = {"LARP_"}, s.in = W;
    setEnv("LARP_X", "no");
    CHECK(capture(s, out) && out == "1 2||a 'b\" c|" + fs::canonical(W).string() + "\ntwo\n");
    REFUSED(Child({{"/no/such/program"}, {}, {}, {}, {}, false}));
    s.argv = {"sh", "-c", "echo start; echo the reason; exit 3"};
    CHECK(refused([&] { runToEnd(s, [](const std::string &) {}, [] { return false; }); }) == "the reason");
    s.argv = {"sh", "-c", "sleep 30 & sleep 30"};
    Child c(s);
    CHECK(c.running());
    c.stop();
    CHECK(!c.running());
#endif
    Paths p;
    p.own = W / "logs", p.log = W / "logs" / "play.log", p.engine = W / "e";
    writeWhole(p.log, "a\x1b[31mERROR\x1b[0m: no adapter\n[larp exited with code 7]\n");
    CHECK(whyEnded(p, 0) == "The game ended with code 7. aERROR: no adapter");
    writeWhole(p.log, "fine\n[larp exited with code 0]\n");
    CHECK(whyEnded(p, 1).empty());
    Game g;
    p.data = W / "rate";
    writeWhole(p.data / "00000000" / "settings.ini", "[video]\nframe_rate = 117\n");
    CHECK(gameStart(p, g, {}).set.at("LARP_FRAME_RATE") == "117" && typedRate("frame_rate", "117") && !typedRate("frame_rate", "9") && !typedRate("frame_rate", "1e3") && !typedRate("gamma", "50"));
    writeWhole(p.data / "00000000" / "settings.ini", "[video]\nframe_rate = 120\n");
    CHECK(!gameStart(p, g, {}).set.count("LARP_FRAME_RATE") && settingsList().find("text") && !gameRunning());
    g.exe = W / "g" / "game_scarlett_master.exe";
    const Start start = gameStart(p, g, {true, true, {"-x"}});
    std::string line;
    for (auto &a : start.argv) line += a + "|";
#ifdef _WIN32
    CHECK(line.find("--execute|--console|series-s|--|-skipToIIS|-x|") != std::string::npos);
#else
    CHECK(line.find("|--|--console|series-s|--|-skipToIIS|-x|") != std::string::npos);
#endif
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    W = fs::absolute(argv[1]);
    setEnv("OLIVE_HOME", text(W / "own"));
    Paths p = findPaths();
    p.engine = W / "engine", p.data = W / "data", p.own = W / "own", p.variables = W / "none";
    try {
        basics();
        settings(p);
        mods(p);
        skies(p);
        sounds();
        saves(p);
        themes();
        slotsAndShare(p);
        games();
        engines(p);
        downloads();
        programs();
    } catch (const std::exception &e) {
        std::cerr << "FAILED: " << e.what() << "\n";
        g_bad++;
    }
    std::cout << g_ok << " checks passed, " << g_bad << " failed\n";
    return g_bad != 0;
}
