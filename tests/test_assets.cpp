#include "tests.h"
#include "../src/assets.h"
#include "../src/files.h"

#include <set>

void testAssets() {
    std::string err;
    // Curated targets: each distinct, each a .png under content/, findable.
    auto targets = replaceableAssets();
    CHECK(targets.size() >= 3);
    std::set<std::string> ids, paths;
    for (auto &t : targets) {
        CHECK(ids.insert(t.id).second && paths.insert(t.apkPath).second);
        CHECK(t.apkPath.rfind("content/", 0) == 0 && t.apkPath.size() > 4 && t.apkPath.substr(t.apkPath.size() - 4) == ".png");
        CHECK(findAsset(t.id) && findAsset(t.id)->apkPath == t.apkPath);
    }
    CHECK(!findAsset("nope"));

    // Game classification: built-ins are universal (shown for every build's game).
    for (auto &t : replaceableAssets()) CHECK(t.game.empty());
    CHECK(assetsForGame("RIVALS").size() == replaceableAssets().size());
    CHECK(assetsForGame("").size() == replaceableAssets().size());
    const AssetTarget tagged{"x", "X", "about", "content/x.png", "RIVALS"};
    CHECK(inGame(tagged, "RIVALS") && !inGame(tagged, "Other") && !inGame(tagged, ""));
    const AssetTarget universal{"u", "U", "about", "content/u.png", ""};
    CHECK(inGame(universal, "RIVALS") && inGame(universal, "") && inGame(universal, "anything"));

    TempDir tmp;
    Paths p;
    p.data = fs::path(tmp.path()) / "data";
    p.overlay = fs::path(tmp.path()) / "overlay";
    p.apk = "tests/data/apk.zip";
    const std::string cur = "content/textures/Cursors/KeyboardMouse/ArrowCursor.png";
    fs::path over = p.overlay / cur;
    std::string png, text;
    readFile("tests/data/dot.png", png);

    CHECK(loadReplacements(p).empty());
    // A good replacement lands in the overlay with our bytes.
    CHECK(replaceAsset(p, cur, "tests/data/dot.png", err));
    CHECK(fs::exists(over) && readFile(over, text) && text == png);
    CHECK(loadReplacements(p).size() == 1 && loadReplacements(p)[0].apkPath == cur);

    // Rejections: unknown apk path, path traversal, non-png target, non-png source, missing source.
    CHECK(!replaceAsset(p, "content/textures/NotReal.png", "tests/data/dot.png", err) && !err.empty());
    CHECK(!replaceAsset(p, "../escape.png", "tests/data/dot.png", err));
    CHECK(!replaceAsset(p, "content/../../x.png", "tests/data/dot.png", err));
    CHECK(!replaceAsset(p, "assets/AndroidManifest.xml", "tests/data/dot.png", err));  // not a .png
    CHECK(!replaceAsset(p, cur, "tests/data/notpng.txt", err));                        // source not a png
    CHECK(!replaceAsset(p, cur, "tests/data/missing.png", err));
    // None of the rejects changed the good replacement.
    CHECK(loadReplacements(p).size() == 1 && readFile(over, text) && text == png);

    // Remove: overlay file goes, since nothing was there before Chablis.
    CHECK(removeReplacement(p, cur, err) && !fs::exists(over) && loadReplacements(p).empty());

    // A file already in the overlay (the user's own) is backed up and restored.
    writeFile(over, "mine");
    CHECK(replaceAsset(p, cur, "tests/data/dot.png", err) && readFile(over, text) && text == png);
    CHECK(replaceAsset(p, cur, "tests/data/dot.png", err));  // second time must not lose the backup
    CHECK(removeReplacement(p, cur, err) && readFile(over, text) && text == "mine");

    // Remove-all clears every Chablis replacement but leaves a pre-existing file.
    std::error_code ec;
    fs::remove(over, ec);  // the cursor starts with nothing of its own
    writeFile(p.overlay / "content/textures/ui/LoadingScreen/LoadingSpinner.png", "keep");
    CHECK(replaceAsset(p, cur, "tests/data/dot.png", err));
    CHECK(removeAllAssets(p, err));
    CHECK(loadReplacements(p).empty() && !fs::exists(over));
    CHECK(readFile(p.overlay / "content/textures/ui/LoadingScreen/LoadingSpinner.png", text) && text == "keep");

    // P0 — a pre-existing file must never be overwritten when its backup can't be made.
    fs::remove_all(p.data, ec);
    fs::remove(over, ec);
    fs::create_directories(p.backups(), ec);
    writeFile(p.backups() / "assetoverlay", "block");  // a plain file where the backup tree must go
    writeFile(over, "mine");
    CHECK(!replaceAsset(p, cur, "tests/data/dot.png", err) && !err.empty());
    CHECK(readFile(over, text) && text == "mine");  // the original is left untouched
    CHECK(loadReplacements(p).empty());             // and no record was written
    fs::remove(p.backups() / "assetoverlay", ec);

    // P0 — when the original can't be restored, keep the record instead of losing it.
    fs::remove_all(p.data, ec);
    writeFile(over, "mine");
    CHECK(replaceAsset(p, cur, "tests/data/dot.png", err));  // backs "mine" up
    fs::remove(p.backups() / "assetoverlay" / cur, ec);      // the backup disappears
    CHECK(!removeReplacement(p, cur, err) && !err.empty());  // can't restore -> refuse
    CHECK(loadReplacements(p).size() == 1);                  // record kept for a retry
    CHECK(readFile(over, text) && text == png);              // and the replacement is left in place

    fs::path backup = p.backups() / "assetoverlay" / cur;
    writeFile(backup, "mine");
    fs::path stateTemp = p.data / "asset-overlay.json.chablis-tmp";
    fs::create_directory(stateTemp);
    CHECK(!removeAllAssets(p, err) && slurp(backup) == "mine" && loadReplacements(p).size() == 1);
    fs::remove(stateTemp);
    CHECK(removeAllAssets(p, err) && slurp(over) == "mine" && loadReplacements(p).empty());
}
