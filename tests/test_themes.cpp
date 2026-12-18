#include "../src/rpc.h"
#include "../src/themes.h"
#include "test.h"

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
json call(RpcContext &ctx, const std::string &method, json args) {
    return dispatchRpc(json{{"id", 1}, {"method", method}, {"args", args}}.dump(), ctx);
}
} // namespace

void testThemes() {
    fs::path root = fs::temp_directory_path() /
                    ("sao-themes-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Store store(Paths{(root / "data").string(), (root / "music").string()});
    RpcContext ctx{store, [](double) {}};
    registerBuiltinRpc();

    // The folder is made on first use, so "Open Themes Folder" always has something to open.
    json r = call(ctx, "listThemes", json::array());
    CHECK(r["ok"] == true && r["result"].empty() && fs::is_directory(root / "data" / "themes"));

    std::ofstream(root / "data" / "themes" / "b.css") << "/**\n * @name B\n */\nbody{color:red}";
    std::ofstream(root / "data" / "themes" / "a.theme.css") << "body{}";
    std::ofstream(root / "data" / "themes" / "notes.txt") << "not a theme";
    r = call(ctx, "listThemes", json::array());
    CHECK(r["result"].size() == 2 && r["result"][0]["file"] == "a.theme.css" && r["result"][1]["file"] == "b.css");
    CHECK(r["result"][1]["css"] == "/**\n * @name B\n */\nbody{color:red}" && r["result"][1]["enabled"] == false);

    CHECK(call(ctx, "setThemeEnabled", {"b.css", true})["ok"] == true);
    CHECK(call(ctx, "listThemes", json::array())["result"][1]["enabled"] == true);
    CHECK(call(ctx, "setThemeEnabled", {"b.css", false})["ok"] == true);
    CHECK(call(ctx, "listThemes", json::array())["result"][1]["enabled"] == false);

    // Only plain .css names inside the themes folder.
    CHECK(themeFileOk("x.css") && themeFileOk("My Theme.theme.css"));
    CHECK(!themeFileOk("../x.css") && !themeFileOk("a/b.css") && !themeFileOk("a\\b.css") && !themeFileOk("x.txt") &&
          !themeFileOk(".css") && !themeFileOk(""));
    CHECK(call(ctx, "setThemeEnabled", {"../x.css", true})["ok"] == false);

    CHECK(call(ctx, "getQuickCss", json::array())["result"] == "");
    CHECK(call(ctx, "setQuickCss", {"a{b:c}"})["ok"] == true);
    CHECK(call(ctx, "getQuickCss", json::array())["result"] == "a{b:c}");
    fs::remove_all(root);
}
