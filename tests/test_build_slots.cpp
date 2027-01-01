#include "tests.h"
#include "../src/assets.h"
#include "../src/build_slots.h"
#include "../src/launch.h"
#include "../src/settings.h"
#include "../src/sky.h"
#include "../gui/audio.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

void testBuildSlots() {
    std::string error;

    // Game round-trips; empty allowed; over 64 bytes rejected; names need not be unique.
    {
        TempDir tmp;
        const fs::path root(tmp.path());
        const Paths p = findPaths(root);
        BuildSlot b, r;
        std::string id;
        CHECK(!saveBuild(p, id, b, "", error));                 // empty name rejected
        b.name = "Morning";
        b.game = "RIVALS";
        CHECK(saveBuild(p, id, b, "", error) && !id.empty());
        CHECK(readBuild(p, id, r, error) && r.name == "Morning" && r.game == "RIVALS");
        b.game.clear();
        std::string id2;
        CHECK(saveBuild(p, id2, b, "", error));                 // empty game allowed
        b.game = std::string(65, 'x');
        std::string id3;
        CHECK(!saveBuild(p, id3, b, "", error));                // over 64 bytes rejected
        b.game = std::string(64, 'y');
        std::string id4;
        CHECK(saveBuild(p, id4, b, "", error) && readBuild(p, id4, r, error) && r.game.size() == 64);  // exactly 64 accepted
        BuildSlot dup;
        dup.name = "Dup";
        std::string ia, ib;
        CHECK(saveBuild(p, ia, dup, "", error) && saveBuild(p, ib, dup, "", error) && ia != ib);
        CHECK(listBuilds(p).size() == 5);                       // Morning, id2, id4, ia, ib
    }

    // The active config round-trips through the JSON helpers and through a save.
    {
        Settings s;
        s.fps = 120;
        s.sky = "builtin:poly-haven-sunrise";
        s.theme = "dark-roast";
        s.packs = {"p1", "p2"};
        s.closeOnLeave = false;
        s.unlicensed = true;
        Settings back = settingsFromJson(settingsToJson(s));
        CHECK(back.fps == 120 && back.sky == "builtin:poly-haven-sunrise" && back.theme == "dark-roast");
        CHECK(back.packs.size() == 2 && back.closeOnLeave == false && back.unlicensed == true);

        // Missing keys -> defaults; out-of-range fps -> default; a non-object -> defaults.
        Settings d = settingsFromJson(nlohmann::json::object());
        CHECK(d.fps == Settings{}.fps && d.sky.empty() && d.theme == Settings{}.theme);
        CHECK(settingsFromJson(nlohmann::json{{"fps", 999999}}).fps == Settings{}.fps);
        CHECK(settingsFromJson(nlohmann::json("not an object")).fps == Settings{}.fps);

        // BuildSlot.config survives save -> read, alongside look and sound.
        TempDir tmp;
        const Paths p = findPaths(fs::path(tmp.path()));
        BuildSlot b, r;
        b.name = "Config save";
        b.sound = "local:hit.wav";
        b.config = s;
        std::string id;
        CHECK(saveBuild(p, id, b, s.sky, error));
        CHECK(readBuild(p, id, r, error));
        CHECK(r.config.fps == 120 && r.config.sky == "builtin:poly-haven-sunrise" && r.config.theme == "dark-roast");
        CHECK(r.config.closeOnLeave == false && r.config.packs.size() == 2 && r.sound == "local:hit.wav");

        // An old save with no "config" key loads as default Settings, name intact.
        BuildSlot old;
        old.name = "Old";
        old.config.fps = 77;                               // non-default, to prove it is NOT read back
        std::string oldId;
        CHECK(saveBuild(p, oldId, old, "", error));
        const auto ofile = p.data / "builds" / (oldId + ".build");
        std::string bytes = slurp(ofile);
        const auto nl1 = bytes.find('\n');                 // end of the magic line
        const auto nl2 = bytes.find('\n', nl1 + 1);        // end of the header line
        nlohmann::json hdr = nlohmann::json::parse(bytes.substr(nl1 + 1, nl2 - nl1 - 1));
        hdr.erase("config");
        CHECK(writeFile(ofile, bytes.substr(0, nl1 + 1) + hdr.dump() + bytes.substr(nl2)));
        BuildSlot oldRead;
        CHECK(readBuild(p, oldId, oldRead, error));
        CHECK(oldRead.config.fps == Settings{}.fps && oldRead.name == "Old");
    }

    // A config with a large FastFlag set round-trips: the save is listed (readMeta),
    // reads back whole (readBuild) and renames — not silently dropped when the header
    // grows past the old fixed cap.
    {
        TempDir tmp;
        const Paths p = findPaths(fs::path(tmp.path()));
        Settings big;
        for (int i = 0; i < 300; ++i)                      // ~10 KB of header JSON, well over 4096
            big.flags["FFlagChablisHeaderPad" + std::to_string(i)] = "true";
        CHECK(big.flags.size() == 300);
        BuildSlot b;
        b.name = "Many flags";
        b.config = big;
        std::string id;
        CHECK(saveBuild(p, id, b, "", error));
        auto metas = listBuilds(p);
        CHECK(metas.size() == 1 && metas.front().name == "Many flags");
        CHECK(metas.front().config.flags.size() == 300);   // meta carries the config for the list row
        BuildSlot r;
        CHECK(readBuild(p, id, r, error) && r.config.flags.size() == 300);
        CHECK(renameBuild(p, id, "Renamed", error));
        auto after = listBuilds(p);
        CHECK(after.size() == 1 && after.front().name == "Renamed");
    }

    // Renaming a save changes only the name; look, sound and config are preserved.
    {
        TempDir tmp;
        const Paths p = findPaths(fs::path(tmp.path()));
        BuildSlot b;
        b.name = "Before";
        b.sound = "local:x.wav";
        b.config.fps = 90;
        std::string id;
        CHECK(saveBuild(p, id, b, "builtin:poly-haven-clouds", error));
        BuildSlot pre;
        CHECK(readBuild(p, id, pre, error));
        const std::string look0 = pre.look.summary();
        CHECK(renameBuild(p, id, "After", error));
        BuildSlot r;
        CHECK(readBuild(p, id, r, error));
        CHECK(r.name == "After" && r.sound == "local:x.wav" && r.config.fps == 90);
        CHECK(r.look.summary() == look0);                  // payload untouched
        CHECK(!renameBuild(p, id, "", error));             // empty name rejected
        CHECK(!renameBuild(p, id, std::string(81, 'x'), error)); // over 80 bytes rejected
        CHECK(!renameBuild(p, "deadbeef0000", "X", error) && error.empty()); // missing id
    }

    // Hard cap of 100; delete frees a slot.
    {
        TempDir tmp;
        const fs::path root(tmp.path());
        const Paths p = findPaths(root);
        for (int i = 0; i < kMaxBuilds; ++i) {
            BuildSlot b;
            b.name = "B" + std::to_string(i);
            std::string id;
            CHECK(saveBuild(p, id, b, "", error));
        }
        CHECK((int)listBuilds(p).size() == kMaxBuilds);
        BuildSlot extra;
        extra.name = "Extra";
        std::string over;
        CHECK(!saveBuild(p, over, extra, "", error) && !error.empty());   // 101st create fails
        CHECK(deleteBuild(p, listBuilds(p).front().id, error));
        std::string ok;
        CHECK(saveBuild(p, ok, extra, "", error));                        // now fits
        CHECK((int)listBuilds(p).size() == kMaxBuilds);
    }

    // Legacy slot files migrate in; a corrupt legacy file is skipped; a corrupt build file reads false.
    {
        TempDir tmp;
        const fs::path root(tmp.path());
        const Paths p = findPaths(root);
        BuildSlot b, b2;
        b.name = "Legacy";
        b2.name = "Legacy2";
        std::string id, id2;
        CHECK(saveBuild(p, id, b, "", error) && saveBuild(p, id2, b2, "", error));
        const auto src = p.data / "builds" / (id + ".build");
        const auto src2 = p.data / "builds" / (id2 + ".build");
        std::error_code ec;
        CHECK(fs::copy_file(src, p.data / "builds/slot-1.build", ec) && !ec);
        CHECK(fs::copy_file(src2, p.data / "builds/slot-3.build", ec) && !ec);
        CHECK(fs::remove(src) && fs::remove(src2));
        CHECK(writeFile(p.data / "builds/slot-2.build", "CHABLIS-BUILD-1\n{bad"));   // corrupt legacy
        auto metas = listBuilds(p);
        std::vector<std::string> names;
        for (auto &m : metas) names.push_back(m.name);
        CHECK(metas.size() == 2);                                        // both valid ones migrate
        CHECK(std::find(names.begin(), names.end(), "Legacy") != names.end());
        CHECK(std::find(names.begin(), names.end(), "Legacy2") != names.end());
        CHECK(!fs::exists(p.data / "builds/slot-1.build") && !fs::exists(p.data / "builds/slot-3.build"));
        CHECK(fs::exists(p.data / "builds/slot-2.build"));               // corrupt one left in place

        BuildSlot r;
        const std::string bad = "0123456789ab";
        CHECK(writeFile(p.data / "builds" / (bad + ".build"), "CHABLIS-BUILD-1\n{bad"));
        CHECK(!readBuild(p, bad, r, error) && !error.empty());            // corrupt body
        CHECK(!readBuild(p, "nothexvalue!", r, error));                   // bad id form
        CHECK(!readBuild(p, "deadbeef0000", r, error) && error.empty());  // missing
    }

    // The list order is stable: editing a build does not move it.
    {
        TempDir tmp;
        const fs::path root(tmp.path());
        const Paths p = findPaths(root);
        BuildSlot a, b, c;
        a.name = "A";
        b.name = "B";
        c.name = "C";
        std::string ia, ib, ic;
        CHECK(saveBuild(p, ia, a, "", error) && saveBuild(p, ib, b, "", error) && saveBuild(p, ic, c, "", error));
        std::vector<std::string> before;
        for (auto &m : listBuilds(p)) before.push_back(m.id);
        usleep(20000);                                   // guarantee a later mtime for the edited file
        b.name = "B edited";
        CHECK(saveBuild(p, ib, b, "", error));           // update in place
        std::vector<std::string> after;
        for (auto &m : listBuilds(p)) after.push_back(m.id);
        CHECK(before == after);                          // the edit did not reorder the list

    }

    // Overlay capture/apply through a saved build is unchanged (the legit path).
    {
        TempDir tmp;
        const fs::path root(tmp.path());
        const Paths p = findPaths(root);
        std::string sky;
        const auto *cursor = findAsset("cursor"), *spinner = findAsset("spinner");
        CHECK(cursor && spinner);
        if (!cursor || !spinner) return;
        auto cursorOver = p.overlay / cursor->apkPath, spinnerOver = p.overlay / spinner->apkPath;
        const std::string png = slurp("tests/data/dot.png"), second = slurp("tests/data/pixel.png");
        CHECK(writeFile(p.apk, slurp("tests/data/apk.zip")));
        CHECK(writeFile(root / "dot.png", png) && writeFile(root / "pixel.png", second));
        CHECK(writeFile(cursorOver, "cursor before Chablis") && writeFile(spinnerOver, "spinner before Chablis"));
        CHECK(replaceAsset(p, cursor->apkPath, root / "dot.png", error));
        BuildSlot build, read;
        build.name = "Morning";
        build.sound = "starter:impactPunch_medium_001";
        build.placeId = "42";
        build.game = "RIVALS";
        std::string id;
        CHECK(saveBuild(p, id, build, "builtin:poly-haven-sunrise", error));
        CHECK(removeReplacement(p, cursor->apkPath, error));
        CHECK(replaceAsset(p, spinner->apkPath, root / "pixel.png", error));
        CHECK(readBuild(p, id, read, error) && read.name == build.name &&
              read.sound == build.sound && read.placeId == build.placeId && read.game == "RIVALS");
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
        auto metas = listBuilds(p);
        CHECK(metas.size() == 1 && metas.front().name == "Morning" && metas.front().game == "RIVALS");
        setenv("PATH", oldPath.c_str(), 1);
    }

    // Built-in skies and sounds decode (unchanged).
    {
        for (const char *id : {"poly-haven-sunrise", "poly-haven-clouds"}) {
            std::array<Image, 6> images;
            CHECK(loadFaces(assetFile(std::string("skies/") + id), images, error));
            for (const auto &face : images) CHECK(face.w == 512 && face.h == 512);
        }
        for (const char *id : {"impactMetal_light_001", "impactPunch_heavy_004", "impactPunch_medium_001"})
            CHECK(soundDecodes(slurp(assetFile(std::string("sounds/") + id + ".wav")), ".wav", error));
    }
}
