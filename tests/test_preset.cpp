#include "tests.h"
#include "../src/assets.h"
#include "../src/cli.h"
#include "../src/launch.h"
#include "../src/preset.h"
#include "../src/sky.h"

#include <cstdlib>
#include <sstream>

namespace {
void field(std::string &bytes, const std::string &value) {
    for (int shift = 24; shift >= 0; shift -= 8) bytes += char((value.size() >> shift) & 255);
    bytes += value;
}

struct FakeFlatpak {
    fs::path file;
    std::string previous = std::getenv("PATH") ? std::getenv("PATH") : "";
    explicit FakeFlatpak(const fs::path &root) : file(root / "bin/flatpak") {
        setenv("PATH", (file.parent_path().string() + ":" + previous).c_str(), 1);
    }
    ~FakeFlatpak() { setenv("PATH", previous.c_str(), 1); }
    void answer(const std::string &script) {
        CHECK(writeFile(file, "#!/bin/sh\n[ \"$1\" = ps ] || exit 99\n" + script + "\n"));
        fs::permissions(file, fs::perms::owner_all);
    }
};
} // namespace

void testPreset() {
    TempDir tmp;
    CHECK(!tmp.path().empty());
    fs::path root(tmp.path());
    Paths from = findPaths(root / "from"), to = findPaths(root / "to");
    FakeFlatpak flatpak(root);
    flatpak.answer("exit 0");

    const auto *cursor = findAsset("cursor");
    const auto *spinner = findAsset("spinner");
    CHECK(cursor && spinner);
    if (!cursor || !spinner) return;
    auto cursorOver = to.overlay / cursor->apkPath, spinnerOver = to.overlay / spinner->apkPath;
    auto cursorBackup = to.backups() / "assetoverlay" / cursor->apkPath;
    auto rawSettings = to.data / "settings.json";
    const std::string settings = R"({"sky":"builtin:clear-day","theme":"/test/custom.css","fps":91,"future":{"keep":true}})";
    const std::string png = slurp("tests/data/dot.png"), second = slurp("tests/data/pixel.png");
    fs::path local = root / "local", file = root / "look.chablis-preset";
    std::string error, savedSky;
    CHECK(writeFile(from.apk, slurp("tests/data/apk.zip")) && writeFile(to.apk, slurp(from.apk)));
    CHECK(writeFile(local / "cursor.png", png) && writeFile(local / "spinner.png", second));
    CHECK(replaceAsset(from, cursor->apkPath, local / "cursor.png", error));
    CHECK(replaceAsset(from, spinner->apkPath, local / "spinner.png", error));
    CHECK(writeFile(from.overlay / "private.png", "local only") && writeFile(from.data / "asset-overlay.json",
          slurp(from.data / "asset-overlay.json").insert(1, R"("private.png":{"source":"/test/secret","backedUp":false},)")));
    CHECK(writeFile(to.overlay / "private.png", "keep unknown") && writeFile(to.data / "asset-overlay.json",
          R"({"private.png":{"source":"/test/private.png","backedUp":false,"future":"kept"}})"));
    CHECK(writeFile(cursorOver, "original custom cursor") && writeFile(spinnerOver, "original custom spinner"));
    CHECK(writeFile(rawSettings, settings));

    auto pano = local / "sky-source.ppm";
    const std::string picture = "P6\n2 1\n255\n" + std::string(6, 'z');
    CHECK(writeFile(pano, picture));
    CHECK(exportPreset(from, "image:" + pano.string(), file, error));
    std::string bytes = slurp(file);
    CHECK(bytes.find(root.string()) == std::string::npos && bytes.find("private.png") == std::string::npos);
    CHECK(!exportPreset(from, "", file, error) && slurp(file) == bytes);
    fs::remove_all(local); // the export must work independently of the original sources

    UniversalPreset preview;
    CHECK(preview.read(file, error) && preview.summary().find("Custom panorama") != std::string::npos);
    CHECK(preview.summary().find(cursor->title) != std::string::npos && preview.summary().find(spinner->title) != std::string::npos);
    CHECK(slurp(rawSettings) == settings && slurp(cursorOver) == "original custom cursor");

    auto expectUntouched = [&] {
        CHECK(slurp(rawSettings) == settings && slurp(cursorOver) == "original custom cursor");
        CHECK(slurp(spinnerOver) == "original custom spinner" && !fs::exists(cursorBackup));
    };
    flatpak.answer("echo org.vinegarhq.Sober");
    CHECK(!preview.apply(to, savedSky, error) && error.find("Roblox is open") != std::string::npos);
    expectUntouched();
    flatpak.answer("exit 7");
    CHECK(!preview.apply(to, savedSky, error) && error.find("Couldn't check") != std::string::npos);
    expectUntouched();
    flatpak.answer("exit 0");
    {
        OverlayLock lock(to, error);
        CHECK(lock && !preview.apply(to, savedSky, error) && error.find("lock") != std::string::npos);
        expectUntouched();
    }

    auto spinnerTmp = fs::path(spinnerOver.string() + ".chablis-tmp");
    CHECK(fs::create_directory(spinnerTmp));
    CHECK(!preview.apply(to, savedSky, error) && error.find("previous overlay was restored") != std::string::npos);
    expectUntouched();
    CHECK(fs::remove(spinnerTmp));
    auto settingsTmp = fs::path(rawSettings.string() + ".chablis-tmp");
    CHECK(fs::create_directory(settingsTmp));
    CHECK(!preview.apply(to, savedSky, error) && error.find("saved sky choice") != std::string::npos);
    expectUntouched();
    CHECK(fs::remove(settingsTmp));

    auto run = [&](std::vector<std::string> args, const std::string &answer, std::string &output) {
        std::istringstream input(answer);
        std::ostringstream out, err;
        int code = runCommand(to, args, input, out, err, [] { return 12; });
        output = out.str() + err.str();
        return code;
    };
    std::string out;
    CHECK(run({"preset-import", file.string()}, "n\n", out) == 0 && out.find("Apply this preset?") != std::string::npos);
    expectUntouched();
    CHECK(run({"preset-import", file.string(), "--yes"}, "", out) == 0 && out.find("Preset imported") != std::string::npos);
    CHECK(readSavedSky(to, savedSky, error) && savedSky.rfind("image:", 0) == 0);
    CHECK(slurp(savedSky.substr(6)) == picture && savedSky.find((to.data / "preset-assets").string()) != std::string::npos);
    std::array<Image, 6> images;
    CHECK(loadFaces(savedSky.substr(6), images, error) && images[0].w == 256);
    CHECK(loadSettings(to).theme == "/test/custom.css" && loadSettings(to).fps == 91);
    CHECK(slurp(rawSettings).find("\"future\"") != std::string::npos);
    CHECK(slurp(cursorOver) == png && slurp(spinnerOver) == second && slurp(cursorBackup) == "original custom cursor");
    CHECK(slurp(to.data / "asset-overlay.json").find("\"future\": \"kept\"") != std::string::npos);
    CHECK(slurp(to.overlay / "private.png") == "keep unknown");

    Settings changed = loadSettings(to);
    changed.fps = 120;
    CHECK(saveSettings(to, changed) && loadSettings(to).fps == 120);
    CHECK(slurp(rawSettings).find("\"future\"") != std::string::npos);

    CHECK(run({"preset-export", (root / "second.chablis-preset").string()}, "", out) == 0);
    CHECK(slurp(root / "second.chablis-preset") == bytes);

    // Replacing an already managed texture must keep the original undo path.
    CHECK(preview.apply(to, savedSky, error) && slurp(cursorBackup) == "original custom cursor");
    CHECK(removeReplacementSafely(to, cursor->apkPath, error) && slurp(cursorOver) == "original custom cursor");
    CHECK(removeReplacementSafely(to, spinner->apkPath, error) && slurp(spinnerOver) == "original custom spinner");
    CHECK(restoreAllAssets(to, error) && readSavedSky(to, savedSky, error) && savedSky.empty());
    CHECK(slurp(rawSettings).find("\"future\"") != std::string::npos);

    // Import resolves only its allowlisted targets and refuses a local symlink.
    CHECK(writeFile(root / "external.png", "private"));
    CHECK(fs::remove(cursorOver));
    fs::create_symlink(root / "external.png", cursorOver);
    CHECK(!preview.apply(to, savedSky, error) && slurp(root / "external.png") == "private" && fs::is_symlink(cursorOver));
    CHECK(fs::remove(cursorOver));

    // Missing slot in the destination APK fails before replacing any texture.
    std::string withoutSpinner = slurp(from.apk);
    for (size_t at = 0; (at = withoutSpinner.find(spinner->apkPath, at)) != std::string::npos; ++at)
        withoutSpinner[at] = 'x';
    CHECK(writeFile(to.apk, withoutSpinner));
    CHECK(!preview.apply(to, savedSky, error) && error.find("doesn't support") != std::string::npos);
    CHECK(!fs::exists(cursorOver) && readSavedSky(to, savedSky, error) && savedSky.empty());

    Paths skyOnly = findPaths(root / "sky-only");
    fs::path faces = root / "faces", six = root / "six.chablis-preset", builtin = root / "builtin.chablis-preset";
    for (const auto *face : kFaces) CHECK(writeFile(faces / (std::string(face) + ".png"), png));
    CHECK(writeFile(faces / "also-ft.png", png));
    CHECK(!exportPreset(skyOnly, "folder:" + faces.string(), six, error) && error.find("more than one") != std::string::npos);
    CHECK(fs::remove(faces / "also-ft.png"));
    CHECK(exportPreset(skyOnly, "folder:" + faces.string(), six, error));
    fs::remove_all(faces);
    CHECK(preview.read(six, error) && preview.summary().find("six-face") != std::string::npos);
    CHECK(preview.apply(skyOnly, savedSky, error) && savedSky.rfind("folder:", 0) == 0 && loadFaces(savedSky.substr(7), images, error));
    CHECK(exportPreset(skyOnly, "builtin:vineyard-sunset", builtin, error));
    CHECK(preview.read(builtin, error) && preview.summary().find("Vineyard Sunset") != std::string::npos);
    CHECK(preview.apply(skyOnly, savedSky, error) && savedSky == "builtin:vineyard-sunset");
    fs::path defaultSky = root / "default.chablis-preset";
    CHECK(exportPreset(skyOnly, "", defaultSky, error) && preview.read(defaultSky, error));
    CHECK(preview.apply(skyOnly, savedSky, error) && savedSky.empty());
    fs::path gallery = skyOnly.data / "skies/gallery";
    for (const auto *face : kFaces) CHECK(writeFile(gallery / (std::string(face) + ".png"), png));
    CHECK(!exportPreset(skyOnly, "folder:" + gallery.string(), root / "gallery.chablis-preset", error));


    // Corrupt versions, fields, lengths, duplicate/unknown slots, and images.
    const std::string magic = "CHABLIS-PRESET\n";
    auto header = [&](char sky, char count) { return magic + char(1) + sky + count; };
    auto target = [&](const std::string &id, const std::string &image) {
        std::string record;
        field(record, id);
        field(record, image);
        return record;
    };
    auto reject = [&](const std::string &payload) {
        auto bad = root / "bad.chablis-preset";
        CHECK(writeFile(bad, payload) && !preview.read(bad, error) && !error.empty());
        CHECK(preview.summary().empty() && !preview.apply(to, savedSky, error));
    };
    reject("{}");
    reject(magic + char(2) + char(0) + char(0));
    reject(header(7, 0));
    reject(header(0, 0) + "trailing");
    reject(header(0, 1) + target("../cursor", png));
    reject(header(0, 1) + target("https://invalid/cursor", png));
    reject(header(0, 1) + target("cursor", "not a PNG"));
    reject(header(0, 2) + target("cursor", png) + target("cursor", second));
    reject(header(0, 1) + std::string(4, char(255)));
    reject(bytes.substr(0, bytes.size() - 1));
    std::string huge = png;
    huge.replace(16, 4, "\x00\x00\x20\x00", 4);
    reject(header(0, 1) + target("cursor", huge));
    auto oversized = root / "anything";
    CHECK(writeFile(oversized, "") && (fs::resize_file(oversized, (96u << 20) + 1), true));
    CHECK(!preview.read(oversized, error) && error.find("96 MiB") != std::string::npos);
}
