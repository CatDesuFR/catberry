// The theme loader's helper side: lists theme files, remembers which are on,
// keeps QuickCSS, opens the folder.
#include "themes.h"

#include "proc.h"
#include "rpc.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
fs::path themesDir(const Store &s) {
    fs::path d = fs::path(s.paths().data) / "themes";
    fs::create_directories(d);
    return d;
}

std::string readAll(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

json enabledList(Store &s) {
    json e = s.readJson("settings.json").value("themes", json::array());
    return e.is_array() ? e : json::array();
}
} // namespace

bool themeFileOk(const std::string &name) {
    if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".css") != 0) return false;
    if (name.find_first_of("/\\:") != std::string::npos || name == ".." || name.rfind("..", 0) == 0) return false;
    return true;
}

void registerThemesRpc() {
    registerRpc("listThemes", [](const json &, RpcContext &ctx) -> json {
        fs::path dir = themesDir(ctx.store);
        json enabled = enabledList(ctx.store);
        std::vector<std::string> names;
        for (const auto &e : fs::directory_iterator(dir))
            if (e.is_regular_file() && themeFileOk(e.path().filename().string())) names.push_back(e.path().filename().string());
        std::sort(names.begin(), names.end());
        json out = json::array();
        for (const std::string &n : names)
            out.push_back({{"file", n},
                           {"css", readAll(dir / n)},
                           {"enabled", std::find(enabled.begin(), enabled.end(), n) != enabled.end()}});
        return out;
    });
    registerRpc("setThemeEnabled", [](const json &args, RpcContext &ctx) -> json {
        std::string name = args.at(0).get<std::string>();
        bool on = args.at(1).get<bool>();
        if (!themeFileOk(name)) throw std::runtime_error("That isn't a theme file");
        ctx.store.update("settings.json", [&](json &s) {
            json list = s.value("themes", json::array());
            if (!list.is_array()) list = json::array();
            json out = json::array();
            for (const json &n : list)
                if (n != name) out.push_back(n);
            if (on) out.push_back(name);
            s["themes"] = out;
        });
        return true;
    });
    registerRpc("getQuickCss", [](const json &, RpcContext &ctx) -> json {
        fs::path p = fs::path(ctx.store.paths().data) / "quick.css";
        return fs::exists(p) ? readAll(p) : std::string();
    });
    registerRpc("setQuickCss", [](const json &args, RpcContext &ctx) -> json {
        fs::path dir(ctx.store.paths().data);
        fs::create_directories(dir);
        fs::path tmp = dir / "quick.css.tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << args.at(0).get<std::string>();
            if (!out) throw std::runtime_error("Couldn't save QuickCSS");
        }
        fs::rename(tmp, dir / "quick.css");
        return true;
    });
    registerRpc("openThemesFolder", [](const json &, RpcContext &ctx) -> json {
        fs::path dir = themesDir(ctx.store);
#ifdef _WIN32
        ShellExecuteW(nullptr, L"open", dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
        spawnDetached({"xdg-open", dir.string()});
#endif
        return dir.string();
    });
}
