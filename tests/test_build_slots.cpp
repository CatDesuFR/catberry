#include "tests.h"
#include "../src/assets.h"
#include "../src/build_slots.h"
#include "../src/launch.h"
#include "../src/sky.h"
#include "../gui/audio.h"

#include <cstdlib>
#include <unistd.h>

void testBuildSlots() {
    TempDir tmp;
    const fs::path root(tmp.path());
    const Paths p = findPaths(root);
    std::string error, sky;
    BuildSlot build, read;
    for (int i = 0; i < kBuildSlots; ++i) {
        CHECK(!readBuildSlot(p, i, read, error) && error.empty());
        build.name = "Build " + std::to_string(i + 1);
        CHECK(saveBuildSlot(p, i, build, "", error));
        CHECK(buildSlotName(p, i) == build.name);
    }
    CHECK(!saveBuildSlot(p, kBuildSlots, build, "", error));
    CHECK(!saveBuildSlot(p, -1, build, "", error));
    build.name.clear();
    CHECK(!saveBuildSlot(p, 0, build, "", error) && buildSlotName(p, 0) == "Build 1");
    auto slot = p.data / "builds/slot-5.build";
    CHECK(writeFile(slot, "CHABLIS-BUILD-1\n{bad"));
    CHECK(!readBuildSlot(p, 4, read, error) && !error.empty());

    const auto *cursor = findAsset("cursor"), *spinner = findAsset("spinner");
    CHECK(cursor && spinner);
    if (!cursor || !spinner) return;
    auto cursorOver = p.overlay / cursor->apkPath, spinnerOver = p.overlay / spinner->apkPath;
    const std::string png = slurp("tests/data/dot.png"), second = slurp("tests/data/pixel.png");
    CHECK(writeFile(p.apk, slurp("tests/data/apk.zip")));
    CHECK(writeFile(root / "dot.png", png) && writeFile(root / "pixel.png", second));
    CHECK(writeFile(cursorOver, "cursor before Chablis") && writeFile(spinnerOver, "spinner before Chablis"));
    CHECK(replaceAsset(p, cursor->apkPath, root / "dot.png", error));
    build.name = "Morning";
    build.sound = "starter:impactPunch_medium_001";
    build.placeId = "42";
    CHECK(saveBuildSlot(p, 0, build, "builtin:poly-haven-sunrise", error));
    CHECK(removeReplacement(p, cursor->apkPath, error));
    CHECK(replaceAsset(p, spinner->apkPath, root / "pixel.png", error));
    CHECK(readBuildSlot(p, 0, read, error) && read.name == build.name &&
          read.sound == build.sound && read.placeId == build.placeId);
    CHECK(read.look.summary().find("Mountain Sunrise") != std::string::npos);
    CHECK(read.look.summary().find(cursor->title) != std::string::npos);
    CHECK(read.look.summary().find(spinner->title) == std::string::npos);
    CHECK(slurp(cursorOver) == "cursor before Chablis" && slurp(spinnerOver) == second);

    const auto fake = root / "bin/flatpak";
    const std::string oldPath = std::getenv("PATH") ? std::getenv("PATH") : "";
    setenv("PATH", (fake.parent_path().string() + ":" + oldPath).c_str(), 1);
    auto flatpak = [&](bool running) {
        CHECK(writeFile(fake, "#!/bin/sh\ncase $1 in\ninfo) exit 0;;\nps) " +
              std::string(running ? "echo org.vinegarhq.Sober" : "true") +
              ";;\nrun) touch '" + (root / "started").string() + "';;\nesac\n"));
        fs::permissions(fake, fs::perms::owner_all);
    };
    flatpak(false);

    auto settingsTmp = p.data / "settings.json.chablis-tmp";
    CHECK(fs::create_directory(settingsTmp));
    {
        OverlayLock lock(p, error);
        const auto restore = slurp(p.data / "asset-overlay.json");
        CHECK(lock && !read.look.applyBuild(p, sky, error, true));
        CHECK(slurp(cursorOver) == "cursor before Chablis" && slurp(spinnerOver) == second);
        CHECK(slurp(p.data / "asset-overlay.json") == restore);
    }
    CHECK(fs::remove(settingsTmp));

    Settings settings;
    CHECK(saveSettings(p, settings));
    flatpak(false);
    CHECK(launch(p, settings, error, &read.look) == LaunchResult::Failed);
    CHECK(error.find("Start Sober once") != std::string::npos && slurp(spinnerOver) == second);
    CHECK(writeFile(p.soberConfig, "{\"fflags\":{}}"));
    flatpak(true);
    CHECK(launch(p, settings, error, &read.look) == LaunchResult::AlreadyRunning && slurp(spinnerOver) == second);
    CHECK(!undoAll(p, error) && slurp(spinnerOver) == second);
    flatpak(false);
    CHECK(launch(p, settings, error, &read.look) == LaunchResult::Started);
    for (int i = 0; i < 100 && !fs::exists(root / "started"); ++i) usleep(10000);
    CHECK(fs::exists(root / "started"));
    CHECK(slurp(cursorOver) == png && slurp(spinnerOver) == "spinner before Chablis");
    CHECK(loadSettings(p).sky.empty());
    {
        OverlayLock lock(p, error);
        CHECK(lock && read.look.applyBuild(p, sky, error, true));
        CHECK(loadSettings(p).sky == "builtin:poly-haven-sunrise");
    }
    CHECK(undoAll(p, error) && slurp(cursorOver) == "cursor before Chablis" &&
          slurp(spinnerOver) == "spinner before Chablis");
    CHECK(buildSlotName(p, 0) == "Morning" && buildSlotName(p, 3) == "Build 4");
    setenv("PATH", oldPath.c_str(), 1);

    for (const char *id : {"poly-haven-sunrise", "poly-haven-clouds"}) {
        std::array<Image, 6> images;
        CHECK(loadFaces(assetFile(std::string("skies/") + id), images, error));
        for (const auto &face : images) CHECK(face.w == 512 && face.h == 512);
    }
    for (const char *id : {"impactMetal_light_001", "impactPunch_heavy_004", "impactPunch_medium_001"})
        CHECK(soundDecodes(slurp(assetFile(std::string("sounds/") + id + ".wav")), ".wav", error));
}
