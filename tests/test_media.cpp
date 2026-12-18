#include "../src/media.h"
#include "test.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
using V = std::vector<std::string>;

void testMedia() {
    CHECK(ytDlpArgs("https://soundcloud.com/a/b", "/m/.partial/x/%(title).150B.%(ext)s", "") ==
          V({"--no-playlist", "--newline", "--progress", "-x", "--audio-format", "mp3", "--embed-thumbnail",
             "--add-metadata", "--print", "after_move:filepath", "-o", "/m/.partial/x/%(title).150B.%(ext)s",
             "https://soundcloud.com/a/b"}));
    V withTools = ytDlpArgs("u", "o", "/tools");
    CHECK(withTools.size() == 15 && withTools[13] == "--ffmpeg-location" && withTools[14] == "/tools");

    CHECK(parseYtDlpProgress("[download]  42.5% of    3.10MiB at  1.2MiB/s ETA 00:01") == 0.425);
    CHECK(parseYtDlpProgress("[ExtractAudio] Destination: x.mp3") < 0);
    CHECK(lastYtDlpError("[soundcloud] x: Downloading\nERROR: [soundcloud] x: Unable to download JSON metadata: HTTP Error 404\n") ==
          "[soundcloud] x: Unable to download JSON metadata: HTTP Error 404");

#ifndef _WIN32
    // A failing download leaves nothing behind in the music folder.
    fs::path root = fs::temp_directory_path() /
                    ("sao-media-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    fs::path fake = root / "fake-yt-dlp";
    std::ofstream(fake) << "#!/bin/sh\n"
                           "out=''; while [ $# -gt 0 ]; do [ \"$1\" = -o ] && out=$2; shift; done\n"
                           "dir=$(dirname \"$out\"); mkdir -p \"$dir\"; echo partial > \"$dir/half.mp3.part\"\n"
                           "echo '[download]  10.0% of 1MiB'\n"
                           "echo 'ERROR: [soundcloud] gone: HTTP Error 404: Not Found' >&2; exit 1\n";
    fs::permissions(fake, fs::perms::owner_all);
    Store store(Paths{(root / "data").string(), (root / "music").string()});
    double seen = -1;
    std::string err;
    try {
        downloadSoundCloud("https://soundcloud.com/a/gone", store, fake.string(), "", [&](double f) { seen = f; });
    } catch (const std::exception &e) {
        err = e.what();
    }
    CHECK(err == "[soundcloud] gone: HTTP Error 404: Not Found");
    CHECK(seen == 0.1);
    size_t left = 0;
    for (auto &e : fs::recursive_directory_iterator(root / "music")) left += e.is_regular_file();
    CHECK(left == 0);
    fs::remove_all(root);
#endif
}
