#include "tests.h"
#include "../src/sky.h"
#include "../src/sky_library.h"
#include "../src/zip.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {
void put(std::string &s, uint32_t v, int n) { for (int i = 0; i < n; i++) s += char(v >> (8 * i)); }

// A zip with stored (not packed) files.
std::string makeZip(const std::vector<std::pair<std::string, std::string>> &files) {
    std::string out, dir;
    for (auto &[name, data] : files) {
        uint32_t at = uint32_t(out.size());
        put(out, 0x04034b50, 4); put(out, 20, 2); put(out, 0, 2); put(out, 0, 2); put(out, 0, 4); put(out, 0, 4);
        put(out, uint32_t(data.size()), 4); put(out, uint32_t(data.size()), 4); put(out, uint32_t(name.size()), 2); put(out, 0, 2);
        out += name + data;
        put(dir, 0x02014b50, 4); put(dir, 20, 2); put(dir, 20, 2); put(dir, 0, 2); put(dir, 0, 2); put(dir, 0, 4); put(dir, 0, 4);
        put(dir, uint32_t(data.size()), 4); put(dir, uint32_t(data.size()), 4); put(dir, uint32_t(name.size()), 2);
        put(dir, 0, 2); put(dir, 0, 2); put(dir, 0, 2); put(dir, 0, 2); put(dir, 0, 4); put(dir, at, 4);
        dir += name;
    }
    uint32_t start = uint32_t(out.size());
    out += dir;
    put(out, 0x06054b50, 4); put(out, 0, 4); put(out, uint32_t(files.size()), 2); put(out, uint32_t(files.size()), 2);
    put(out, uint32_t(dir.size()), 4); put(out, start, 4); put(out, 0, 2);
    return out;
}

SkyFormat format(int size, uint32_t gl = kEtc1) {
    SkyFormat f;
    f.size = size;
    f.glFormat = gl;
    while (size >> f.mips) f.mips++;
    std::string h("\xABKTX 11\xBB\r\n\x1A\n", 12);
    for (uint32_t v : {0x04030201u, 0u, 1u, 0u, gl, 0x1907u, uint32_t(size), uint32_t(size), 0u, 0u, 1u, uint32_t(f.mips), 0u}) put(h, v, 4);
    f.header = h;
    return f;
}

Image flat(int size, int r, int g, int b) {
    Image i{size, size, {}};
    for (int n = 0; n < size * size; n++) { i.rgb.push_back(uint8_t(r)); i.rgb.push_back(uint8_t(g)); i.rgb.push_back(uint8_t(b)); }
    return i;
}

void installApk(const Paths &p, const SkyFormat &f, const std::string &extra = "") {
    std::vector<std::pair<std::string, std::string>> files = {{"assets/other.txt", "x" + extra}};
    for (auto face : kFaces)
        files.push_back({std::string("assets/android/textures/sky/sky512_") + face + ".tex", encodeKtx(flat(f.size, 90, 120, 200), f)});
    writeFile(p.apk, makeZip(files));
}

std::string ppm(const Image &i) {
    return "P6\n" + std::to_string(i.w) + " " + std::to_string(i.h) + "\n255\n" + std::string(i.rgb.begin(), i.rgb.end());
}
bool near(const Image &i, int x, int y, int r, int g, int b, int off = 14) {
    const uint8_t *p = &i.rgb[size_t(y * i.w + x) * 3];
    return std::abs(p[0] - r) <= off && std::abs(p[1] - g) <= off && std::abs(p[2] - b) <= off;
}
} // namespace

void testSky() {
    TempDir tmp;
    Paths p = findPaths(tmp.path());
    std::string msg;

    // Zip
    writeFile(p.data / "a.zip", makeZip({{"one", "1"}, {"d/two", "22"}}));
    std::string s;
    Zip z(p.data / "a.zip");
    CHECK(z.ok() && z.names().size() == 2 && z.read("d/two", s) && s == "22" && !z.read("three", s));
    CHECK(!z.read("d/two", s, 1));
    writeFile(p.data / "b.zip", "not a zip");
    CHECK(!Zip(p.data / "b.zip").ok() && !Zip(p.data / "none.zip").ok());

    // ETC1 there and back
    SkyFormat f = format(16), g;
    std::string k = encodeKtx(flat(16, 200, 100, 50), f);
    Image back;
    CHECK(readFormat(k, g) && g.size == 16 && g.mips == 5 && g.header == f.header);
    CHECK(k.size() == 64 + 5 * 4 + 8 * (16 + 4 + 1 + 1 + 1));
    CHECK(decodeKtx(k, back) && back.w == 16 && near(back, 3, 9, 200, 100, 50));
    CHECK(!readFormat("hello", g) && !readFormat(k.substr(0, 40), g) && !decodeKtx(k.substr(0, 80), back));

    // A panorama: each direction a colour. The middle is in front.
    Image pano{64, 32, std::vector<uint8_t>(64 * 32 * 3)};
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            int c = y < 8 ? 4 : y >= 24 ? 5 : x < 8 || x >= 56 ? 1 : x < 24 ? 3 : x < 40 ? 0 : 2;  // bk rt ft lf
            for (int j = 0; j < 3; j++) pano.rgb[size_t(y * 64 + x) * 3 + size_t(j)] = uint8_t(20 + 40 * ((c >> j) & 1) * 4 + c * 5);
        }
    for (int c = 0; c < 6; c++) {
        Image face = faceFromPanorama(pano, c, 16);
        CHECK(face.w == 16 && near(face, 8, 8, 20 + 160 * (c & 1) + c * 5, 20 + 160 * (c >> 1 & 1) + c * 5, 20 + 160 * (c >> 2 & 1) + c * 5, 2));
    }

    // Local entries are shared across profiles, and a bad folder leaves the library intact.
    const auto group = fs::path(tmp.path()) / "sky group";
    const auto blue = group / "Blue sky", red = group / "Red sky";
    for (auto face : kFaces) {
        writeFile(blue / (std::string(face) + ".ppm"), ppm(flat(8, 40, 100, 220)));
        writeFile(red / (std::string(face) + ".ppm"), ppm(flat(8, 220, 100, 40)));
    }
    const auto redUp = red / "up.ppm";
    const auto redImage = slurp(redUp);
    std::vector<LocalSky> library;
    std::string choice;
    CHECK(readLocalSkies(p, library, msg) && library.empty());
    CHECK(registerLocalSkies(p, blue, false, library, choice, msg) && library.size() == 1 &&
          choice == "folder:" + blue.string());
    writeFile(redUp, "bad image");
    CHECK(!registerLocalSkies(p, group, true, library, choice, msg) && !msg.empty() && choice.empty());
    Paths profile = p;
    profile.profile = p.data / "example-profile";
    CHECK(readLocalSkies(profile, library, msg) && library.size() == 1 && library.front().name == "Blue sky");
    writeFile(redUp, redImage);
    CHECK(registerLocalSkies(profile, group, true, library, choice, msg) && library.size() == 2);
    CHECK(registerLocalSkies(p, red, false, library, choice, msg) && library.size() == 2 &&
          choice == "folder:" + red.string());
    CHECK(unregisterLocalSky(p, choice, library, msg) && library.size() == 1 && slurp(redUp) == redImage);
    CHECK(readLocalSkies(p, library, msg) && library.size() == 1 && library.front().folder == blue);
    const auto catalog = p.data / "sky-library.json";
    writeFile(catalog, "{broken");
    CHECK(!registerLocalSkies(p, red, false, library, choice, msg) && slurp(catalog) == "{broken");

    // Applying
    fs::path six = fs::path(tmp.path()) / "six";
    for (auto face : kFaces) writeFile(six / (std::string("my_") + face + ".ppm"), ppm(flat(8, 220, 40, 40)));
    std::string sky = "folder:" + six.string();
    CHECK(applySky(p, sky, msg) == SkyResult::Failed && !msg.empty());  // no Roblox yet
    installApk(p, f);
    CHECK(skyOutdated(p, sky));
    writeFile(p.overlay / "mine/cursor.png", "keep");
    CHECK(applySky(p, sky, msg) == SkyResult::Applied && !skyOutdated(p, sky) && skyOutdated(p, "builtin:x"));
    fs::path ft = p.overlay / "android/textures/sky/sky512_ft.tex";
    CHECK(decodeKtx(slurp(ft), back) && back.w == 16 && near(back, 8, 8, 220, 40, 40) && slurp(ft).size() == k.size());

    installApk(p, format(32), "update");  // Roblox updated, bigger sky
    CHECK(skyOutdated(p, sky) && applySky(p, sky, msg) == SkyResult::Applied && decodeKtx(slurp(ft), back) && back.w == 32);

    // A missing face, or something that isn't an image: the old sky stays.
    fs::remove(six / "my_up.ppm");
    CHECK(applySky(p, sky, msg) == SkyResult::BadImage && fs::exists(ft));
    writeFile(six / "my_up.ppm", "nope");
    CHECK(applySky(p, sky, msg) == SkyResult::BadImage && fs::exists(ft));
    writeFile(six / "my_up.ppm", ppm(flat(8, 1, 1, 1)));

    std::string k2 = encodeKtx(flat(16, 1, 1, 1), f);
    uint32_t newer = 0x9274;  // ETC2: a format Chablis can't write
    std::memcpy(&k2[28], &newer, 4);
    writeFile(p.apk, makeZip({{"assets/android/textures/sky/sky512_ft.tex", k2}}));
    CHECK(applySky(p, sky, msg) == SkyResult::UnknownFormat && !fs::exists(ft) && !msg.empty());
    CHECK(slurp(p.overlay / "mine/cursor.png") == "keep");

    installApk(p, f);
    CHECK(applySky(p, sky, msg) == SkyResult::Applied && fs::exists(ft));
    CHECK(applySky(p, "", msg) == SkyResult::Applied && !fs::exists(ft) && slurp(p.overlay / "mine/cursor.png") == "keep");
    CHECK(!skyOutdated(p, ""));
    CHECK(applySky(p, "builtin:../../x", msg) == SkyResult::BadImage);

    // Someone's own sky mod is left alone, and comes back when Chablis's sky goes.
    fs::path up = p.overlay / "android/textures/sky/sky512_up.tex";
    removeSky(p);
    writeFile(ft, "their front");
    CHECK(!skyOutdated(p, ""));
    CHECK(applySky(p, "", msg) == SkyResult::Applied && slurp(ft) == "their front");
    CHECK(applySky(p, sky, msg) == SkyResult::Applied && slurp(ft).size() == k.size() && fs::exists(up));
    CHECK(applySky(p, sky, msg) == SkyResult::Applied);  // a second time must not back up our own
    removeSky(p);
    CHECK(slurp(ft) == "their front" && !fs::exists(up));
    fs::remove(ft);

    // New pictures under the same name are noticed.
    CHECK(applySky(p, sky, msg) == SkyResult::Applied && !skyOutdated(p, sky));
    for (auto face : kFaces) writeFile(six / (std::string("my_") + face + ".ppm"), ppm(flat(9, 30, 200, 30)));
    CHECK(skyOutdated(p, sky) && applySky(p, sky, msg) == SkyResult::Applied && decodeKtx(slurp(ft), back) && near(back, 8, 8, 30, 200, 30));

    // Odd folder names, tiny pictures and huge ones.
    fs::path odd = fs::path(tmp.path()) / "caf\xe9";
    for (auto face : kFaces) writeFile(odd / (std::string(face) + ".ppm"), ppm(flat(8, 9, 9, 9)));
    CHECK(applySky(p, "folder:" + odd.string(), msg) == SkyResult::Applied);
    CHECK(resize(Image{}, 4, 4).rgb.size() == 48);
    CHECK(!loadImage("P6\n16000 16000\n255\n", back) && !loadImage(ppm(flat(64, 1, 1, 1)), back, 32) && loadImage(ppm(flat(64, 1, 1, 1)), back));

    // One picture as a panorama
    writeFile(fs::path(tmp.path()) / "pano.ppm", ppm(pano));
    CHECK(applySky(p, "image:" + (fs::path(tmp.path()) / "pano.ppm").string(), msg) == SkyResult::Applied);

    // If a sky mod that was there before can't be restored, undo refuses and keeps
    // the record, rather than dropping the way back to it.
    installApk(p, f);
    removeSky(p);
    writeFile(ft, "prior mod");
    writeFile(up, "prior top");
    CHECK(applySky(p, sky, msg) == SkyResult::Applied);  // backs "prior mod" up
    installApk(p, format(32), "another update");
    CHECK(skyOutdated(p, sky) && applySky(p, sky, msg) == SkyResult::Applied);
    fs::path keptFt = p.backups() / "sky" / "sky512_ft.tex";
    fs::path keptUp = p.backups() / "sky" / "sky512_up.tex";
    fs::rename(keptUp, keptUp.string() + ".saved");
    fs::create_directory(keptUp);  // an unreadable backup, even when tests run as root
    CHECK(!removeSky(p));
    CHECK(fs::exists(p.data / "sky-applied.json"));  // and keeps the record for a retry
    CHECK(slurp(ft) == "prior mod" && fs::exists(keptFt));
    fs::remove(keptUp);
    fs::rename(keptUp.string() + ".saved", keptUp);
    CHECK(removeSky(p) && slurp(ft) == "prior mod" && slurp(up) == "prior top");
    CHECK(removeSky(p) && slurp(ft) == "prior mod" && slurp(up) == "prior top");
}
