#include <thread>
#include "../src/store.h"
#include "test.h"

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
fs::path tempDir() {
    static int n = 0;
    fs::path d = fs::temp_directory_path() /
                 ("sao-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" +
                  std::to_string(++n));
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}
void writeFile(const fs::path &p, const std::string &s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}
size_t countFiles(const fs::path &d) {
    size_t n = 0;
    if (fs::exists(d))
        for (auto &e : fs::directory_iterator(d))
            if (e.is_regular_file()) ++n;
    return n;
}
} // namespace

void testStore() {
    fs::path root = tempDir();
    Paths p{(root / "data").string(), (root / "music").string()};
    Store s(p);

    // Same file imported twice is reused, not copied again.
    writeFile(root / "src1/a.mp3", "AAA");
    std::string first = s.importFile((root / "src1/a.mp3").string());
    CHECK(s.importFile((root / "src1/a.mp3").string()) == first);
    CHECK(first == (fs::path(p.music) / "a.mp3").string());
    CHECK(countFiles(p.music) == 1);

    // Different files with the same name get numbered.
    writeFile(root / "src2/a.mp3", "BBB");
    writeFile(root / "src3/a.mp3", "CCC");
    CHECK(s.importFile((root / "src2/a.mp3").string()) == (fs::path(p.music) / "a (2).mp3").string());
    CHECK(s.importFile((root / "src3/a.mp3").string()) == (fs::path(p.music) / "a (3).mp3").string());

    // Edits round-trip and survive a new Store.
    s.setEdit("spotify:track:x", {"T", "A", ""});
    CHECK(s.edits().at("spotify:track:x").title == "T");
    CHECK(Store(p).edits().at("spotify:track:x").artist == "A");
    s.resetEdit("spotify:track:x");
    CHECK(Store(p).edits().count("spotify:track:x") == 0);

    // A corrupt file reads as empty.
    writeFile(fs::path(p.data) / "edits.json", "{");
    CHECK(Store(p).edits().empty());
    CHECK(s.readJson("missing.json").empty());

    // Covers are named by content and stored once.
    writeFile(root / "c/cover.png", "PNGDATA");
    std::string c1 = s.saveCover((root / "c/cover.png").string());
    CHECK(s.saveCover((root / "c/cover.png").string()) == c1);
    CHECK(c1.size() == 7 + 16 + 4 && c1.rfind("covers/", 0) == 0 && c1.substr(23) == ".png");
    CHECK(countFiles(fs::path(p.data) / "covers") == 1);

    fs::remove_all(root);
}

// Review issue 2: saves from several RPC threads at once.
void testStoreConcurrent() {
    fs::path root = fs::temp_directory_path() /
                    ("sao-conc-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Store store(Paths{(root / "data").string(), (root / "music").string()});
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; t++)
        threads.emplace_back([&, t] {
            for (int i = 0; i < 25; i++) {
                store.setEdit("spotify:track:" + std::to_string(t) + "-" + std::to_string(i), Edit{"T", "", ""});
                store.update("settings.json", [&](nlohmann::json &j) { j[std::to_string(t)] = i; });
                store.writeJson("playlists.json", nlohmann::json{{"t", t}, {"pad", std::string(4000 - t * 400, 'x')}});
            }
        });
    for (auto &th : threads) th.join();
    CHECK(store.edits().size() == 200);
    nlohmann::json s = store.readJson("settings.json");
    CHECK(s.size() == 8 && s["7"] == 24);
    std::ifstream in(root / "data" / "playlists.json");
    CHECK(!nlohmann::json::parse(in, nullptr, false).is_discarded());

    // A corrupt file is kept aside, not silently replaced by {}.
    std::ofstream(root / "data" / "edits.json") << "{\"a\":";
    CHECK(store.edits().empty());
    CHECK(fs::exists(root / "data" / "edits.json.bad"));
    fs::remove_all(root);
}
