#include "paths.h"

#include <map>

#ifdef _WIN32
#include <windows.h>
#endif

#ifndef OLIVE_SHARE
#define OLIVE_SHARE "/usr/share/catberry-olive"
#endif

fs::path exeDir() {
#ifdef _WIN32
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), DWORD(name.size())));
    return fs::path(name).parent_path();
#else
    std::error_code ec;
    return fs::read_symlink("/proc/self/exe", ec).parent_path();
#endif
}

fs::path asset(const std::string &name) {
    std::error_code ec;
    for (const fs::path &dir : {env("OLIVE_ASSETS"), exeDir() / "assets", exeDir() / "catberry-olive-files" / "assets",
                                exeDir().parent_path() / "share" / "catberry-olive", fs::path(OLIVE_SHARE)})
        if (!dir.empty() && fs::exists(dir / name, ec)) return dir / name;
    return {};
}

bool Paths::installed() const {
    std::error_code ec;
    return !engine.empty() && fs::is_regular_file(engine / "bin" / "larp.exe", ec) && fs::file_size(engine / "bin" / "larp.exe", ec) > 0;
}

#ifndef _WIN32
// linux.env is a shell file: plain assignments are read, nothing in it is run.
static std::map<std::string, std::string> assignments(const fs::path &file) {
    std::map<std::string, std::string> out;
    for (std::string line : split(readOrEmpty(file, 1 << 20), '\n')) {
        line = trim(line);
        if (startsWith(line, "export ")) line = trim(line.substr(7));
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != eq) continue;
        std::string value = line.substr(eq + 1), full;
        const char q = value.empty() ? 0 : value[0];
        if (q == '"' || q == '\'') {
            const size_t end = value.find(q, 1);
            if (end == std::string::npos) continue;
            value = value.substr(1, end - 1);
        } else value = value.substr(0, value.find_first_of(" \t#;"));
        if (q != '\'') {
            if (startsWith(value, "~/") && q != '"') value = envText("HOME") + value.substr(1);
            for (size_t i = 0; i < value.size();) {
                if (value[i] != '$') { full += value[i++]; continue; }
                const bool braces = i + 1 < value.size() && value[i + 1] == '{';
                size_t from = i + 1 + braces, to = from;
                while (to < value.size() && (isalnum((unsigned char)value[to]) || value[to] == '_')) to++;
                if (to == from || (braces && (to >= value.size() || value[to] != '}'))) { full.clear(); break; }
                const std::string name = value.substr(from, to - from);
                full += out.count(name) ? out[name] : envText(name.c_str());
                i = to + braces;
            }
            value = full;
        }
        out[line.substr(0, eq)] = value;
    }
    return out;
}
#endif

static void places(Paths &p) {
#ifdef _WIN32
    p.variables = p.engine / "user.env";
    p.data = p.engine / "data";
    for (auto &line : split(readOrEmpty(p.variables, 1 << 20), '\n'))
        if (startsWith(trim(line), "LARP_DATA_DIR=") && trim(line).size() > 14) p.data = p.engine / path8(trim(line).substr(14));
    p.log = p.engine / "logs" / "play.log";
#else
    const std::string home = envText("HOME");
    fs::path config = env("XDG_CONFIG_HOME");
    if (config.empty()) config = home + "/.config";
    fs::path file = env("LARP_LINUX_CONFIG");
    if (file.empty() || file == "/dev/null") file = config / "larp" / "linux.env";
    p.variables = file.parent_path() / "launch.ini";
    const auto in = assignments(file);
    auto var = [&](const std::string &name) {
        const std::string own = envText(name.c_str()), theirs = in.count(name) ? in.at(name) : "";
        return startsWith(name, "LARP_") ? (own.empty() ? theirs : own) : theirs.empty() ? own : theirs;
    };
    fs::path root = var("LARP_LINUX_DATA");
    if (root.empty()) root = var("LARP_HOME");
    if (root.empty()) root = (var("XDG_DATA_HOME").empty() ? home + "/.local/share" : var("XDG_DATA_HOME")) + "/larp";
    p.data = root / "data";
    std::string as = var("LARP_DATA_DIR");  // as Wine sees it
    if (!as.empty()) {
        for (char &c : as) if (c == '\\') c = '/';
        if (startsWith(lower(as), "z:/")) as = as.substr(2);
        if (startsWith(as, "/")) p.data = as;
    }
    p.log = var("LARP_LINUX_LOG").empty() ? root / "play.log" : fs::path(var("LARP_LINUX_LOG"));
#endif
}

Paths findPaths() {
    Paths p;
#ifdef _WIN32
    p.config = env("APPDATA") / "catberry" / "olive.conf";
    p.own = env("LOCALAPPDATA") / "catberry" / "olive";
#else
    fs::path config = env("XDG_CONFIG_HOME"), data = env("XDG_DATA_HOME");
    p.config = (config.empty() ? env("HOME") / ".config" : config) / "catberry" / "olive.conf";
    p.own = (data.empty() ? env("HOME") / ".local" / "share" : data) / "catberry" / "olive";
#endif
    if (fs::path home = env("OLIVE_HOME"); !home.empty()) p.own = home;
    const std::string line = trim(readOrEmpty(p.config, 1 << 16).substr(0, readOrEmpty(p.config, 1 << 16).find('\n')));
    p.engine = line.empty() || !isUtf8(line) ? p.own / "engine" : path8(line);
    places(p);
    return p;
}

Paths useEngine(const fs::path &dir) {
    const std::string name = text(dir);
    if (name.find_first_of("\r\n") != std::string::npos) throw Fail("A folder name with a line break cannot be used.");
    Paths p = findPaths();
    writeWhole(p.config, name + "\n");
    p.engine = dir;
    places(p);
    return p;
}
