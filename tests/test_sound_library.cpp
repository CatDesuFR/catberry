#include "tests.h"
#include "../gui/sound_library.h"
#include "../gui/audio.h"
#include "../src/sky.h"

#include <map>

namespace {
std::string wave(unsigned frames) {
    std::string bytes;
    auto littleEndian = [&](unsigned value, int width) {
        for (int i = 0; i < width; ++i) bytes += char((value >> (8 * i)) & 255);
    };
    bytes += "RIFF";
    littleEndian(36 + frames * 2, 4);
    bytes += "WAVEfmt ";
    littleEndian(16, 4);
    littleEndian(1, 2);  // PCM
    littleEndian(1, 2);  // mono
    littleEndian(8000, 4);
    littleEndian(16000, 4);
    littleEndian(2, 2);
    littleEndian(16, 2);
    bytes += "data";
    littleEndian(frames * 2, 4);
    bytes.append(frames * 2, '\0');
    return bytes;
}
}

void testSoundLibrary() {
    std::map<std::string, int> categoryCounts;
    std::string decodeError;
    for (const auto &entry : bundledSoundCatalog()) {
        ++categoryCounts[entry.category];
        CHECK(findBundledSound("starter:" + entry.id) == &entry);
        CHECK(soundDecodes(slurp(assetFile(entry.asset)), ".wav", decodeError));
    }
    const std::map<std::string, int> expected = {{"", 5}, {"Fire", 15}, {"Hit", 25}, {"Reload", 7},
                                                 {"Equip", 1}, {"Kill", 1}};
    CHECK(categoryCounts == expected);
    const auto *kill = findBundledSound("starter:kill");
    CHECK(kill && kill->title == "Kill" && kill->category == "Kill");
    for (const char *id : {"hit", "headshot", "kill", "click", "win", "lose",
                           "impactMetal_light_001", "impactPunch_heavy_004", "impactPunch_medium_001",
                           "shoot", "reload", "equip"}) {
        const auto *entry = findBundledSound("starter:" + std::string(id));
        CHECK(entry && entry->asset == "sounds/" + std::string(id) + ".wav");
    }
    CHECK(!findBundledSound("starter:missing"));
    CHECK(!findBundledSound("local:shoot.wav"));

    TempDir tmp;
    CHECK(!tmp.path().empty());
    if (tmp.path().empty()) return;
    const fs::path home = tmp.path();
    const auto paths = findPaths(home);
    std::string error;
    CHECK(listSounds(paths, error).empty() && error.empty());
    CHECK(!fs::exists(paths.data));

    const auto source = home / "originals" / "My hit.WAV";
    const auto bytes = wave(800);
    CHECK(writeFile(source, bytes));
    const auto invalid = source.parent_path() / "invalid.wav";
    CHECK(writeFile(invalid, "This is not audio"));
    CHECK(!importSound(paths, invalid, error) && !error.empty());
    CHECK(writeFile(invalid, wave(0)));
    CHECK(!importSound(paths, invalid, error) && !error.empty());
    CHECK(writeFile(invalid, bytes.substr(0, 40)));
    CHECK(!importSound(paths, invalid, error) && !error.empty());
    CHECK(writeFile(invalid, wave(8000 * 121)));
    CHECK(!importSound(paths, invalid, error) && error.find("2 minutes") != std::string::npos);
    CHECK(writeFile(invalid, ""));
    fs::resize_file(invalid, (20u << 20) + 1);
    CHECK(!importSound(paths, invalid, error) && error.find("20 MiB") != std::string::npos);
    const auto mislabeled = source.parent_path() / "wrong.mp3";
    CHECK(writeFile(mislabeled, bytes));
    CHECK(!importSound(paths, mislabeled, error));
    CHECK(listSounds(paths, error).empty() && error.empty());

    CHECK(importSound(paths, source, error) && error.empty());
    // Rebuilding Paths and listing from disk simulates reopening the library.
    const auto reopened = findPaths(home);
    const auto names = listSounds(reopened, error);
    CHECK(names == std::vector<fs::path>{source.filename()} && error.empty());
    const auto copy = librarySoundPath(reopened, source.filename());
    CHECK(copy != source && slurp(copy) == bytes);
    CHECK(!importSound(reopened, source, error) && error.find("already") != std::string::npos);
    CHECK(slurp(copy) == bytes && slurp(source) == bytes);
    const auto link = copy.parent_path() / "linked.wav";
    fs::create_symlink(source, link);
    CHECK(listSounds(reopened, error) == names);
    CHECK(librarySoundPath(reopened, link.filename()).empty());
    CHECK(!removeSound(reopened, link.filename()));
    CHECK(!removeSound(reopened, source));
    CHECK(!removeSound(reopened, "../My hit.WAV"));
    CHECK(removeSound(reopened, source.filename()));
    CHECK(!fs::exists(copy) && slurp(source) == bytes);
    CHECK(listSounds(reopened, error).empty() && error.empty());
    CHECK(!fs::exists(paths.overlay));

    // Renaming a library sound moves the copy to the new filename.
    CHECK(importSound(reopened, source, error));
    CHECK(renameSound(reopened, source.filename(), "Renamed.wav", error) && error.empty());
    CHECK(librarySoundPath(reopened, source.filename()).empty());
    CHECK(slurp(librarySoundPath(reopened, "Renamed.wav")) == bytes);
    const auto second = home / "originals" / "Second.wav";
    CHECK(writeFile(second, wave(400)) && importSound(reopened, second, error));
    CHECK(!renameSound(reopened, "Second.wav", "Renamed.wav", error) && error.find("already") != std::string::npos);
    CHECK(!renameSound(reopened, "Renamed.wav", "bad.txt", error));        // bad extension
    CHECK(!renameSound(reopened, "Renamed.wav", "../escape.wav", error));  // folder in name
    CHECK(!renameSound(reopened, "missing.wav", "x.wav", error));          // source missing
}
