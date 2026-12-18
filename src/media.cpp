#include "media.h"

#include "dialogs.h"
#include "proc.h"
#include "rpc.h"

#include <cstdlib>
#include <filesystem>
#include <random>
#include <sstream>
#include <stdexcept>
#include <set>
#include <mutex>

namespace fs = std::filesystem;
using nlohmann::json;

std::vector<std::string> ytDlpArgs(const std::string &url, const std::string &outTemplate, const std::string &toolsDir) {
    std::vector<std::string> a = {"--no-playlist", "--newline", "--progress", "-x", "--audio-format", "mp3", "--embed-thumbnail",
                                  "--add-metadata", "--print", "after_move:filepath", "-o", outTemplate};
    if (!toolsDir.empty()) {
        a.push_back("--ffmpeg-location");
        a.push_back(toolsDir);
    }
    // One track even if a short link turns out to be a set; "--" so the link
    // can never be read as an option.
    for (const char *x : {"-I", "1", "--"}) a.push_back(x);
    a.push_back(url);
    return a;
}

double parseYtDlpProgress(const std::string &line) {
    if (line.rfind("[download]", 0) != 0) return -1;
    size_t pct = line.find('%');
    if (pct == std::string::npos) return -1;
    size_t start = line.find_last_of(' ', pct);
    try {
        return std::stod(line.substr(start + 1, pct - start - 1)) / 100.0;
    } catch (...) {
        return -1;
    }
}

std::string lastYtDlpError(const std::string &output) {
    std::istringstream in(output);
    std::string last;
    for (std::string line; std::getline(in, line);)
        if (line.rfind("ERROR: ", 0) == 0) last = line.substr(7);
    return last;
}

std::optional<std::string> findTool(const std::string &name, const Paths &p) {
#ifdef _WIN32
    fs::path local = fs::path(p.data) / "tools" / (name + ".exe");
    if (fs::exists(local)) return local.string();
    const char sep = ';';
    std::string exe = name + ".exe";
#else
    (void)p;
    const char sep = ':';
    std::string exe = name;
#endif
    const char *path = std::getenv("PATH");
    std::istringstream dirs(path ? path : "/usr/local/bin:/usr/bin");
    for (std::string dir; std::getline(dirs, dir, sep);) {
        if (dir.empty()) continue;
        fs::path c = fs::path(dir) / exe;
        std::error_code ec;
        if (fs::is_regular_file(c, ec)) return c.string();
    }
    return std::nullopt;
}

AudioInfo probeAudio(const std::string &path, const Paths &p) {
    AudioInfo info;
    info.path = path;
    info.fileName = fs::path(path).filename().string();
    auto ffprobe = findTool("ffprobe", p);
    if (!ffprobe) return info;
    std::string out;
    runAndWait({*ffprobe, "-v", "quiet", "-print_format", "json", "-show_format", path}, &out);
    json j = json::parse(out, nullptr, false);
    if (!j.is_object() || !j.contains("format")) return info;
    const json &f = j["format"];
    json tags = f.value("tags", json::object());
    auto tag = [&](const char *key) {
        for (auto &[k, v] : tags.items()) {
            std::string lk = k;
            for (char &c : lk) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (lk == key && v.is_string()) return v.get<std::string>();
        }
        return std::string();
    };
    info.title = tag("title");
    info.artist = tag("artist");
    info.album = tag("album");
    try {
        info.durationMs = static_cast<long long>(std::stod(f.value("duration", "0")) * 1000);
    } catch (...) {
    }
    return info;
}

AudioInfo downloadSoundCloud(const std::string &url, Store &store, const std::string &ytDlp, const std::string &toolsDir,
                             const std::function<void(double)> &progress) {
    std::mt19937_64 rng{std::random_device{}()};
    fs::path partial = fs::path(store.paths().music) / ".partial" / std::to_string(rng());
    fs::create_directories(partial);
    std::string output, finalPath;
    std::vector<std::string> argv = {ytDlp};
    for (auto &a : ytDlpArgs(url, (partial / "%(title).150B.%(ext)s").string(), toolsDir)) argv.push_back(a);
    int code = runStreaming(argv, [&](const std::string &line) {
        output += line + "\n";
        double f = parseYtDlpProgress(line);
        if (f >= 0 && progress) progress(f);
        std::error_code ec;
        if (!line.empty() && line[0] != '[' && fs::is_regular_file(line, ec)) finalPath = line;
    });
    auto cleanup = [&] {
        std::error_code ec;
        fs::remove_all(partial, ec);
        fs::remove(partial.parent_path(), ec); // only if empty
    };
    if (code != 0 || finalPath.empty()) {
        cleanup();
        std::string err = lastYtDlpError(output);
        throw std::runtime_error(err.empty() ? "yt-dlp failed (exit " + std::to_string(code) + ")" : err);
    }
    std::string imported;
    try {
        imported = store.importFile(finalPath);
    } catch (...) {
        cleanup();
        throw;
    }
    cleanup();
    return probeAudio(imported, store.paths());
}

namespace {
json infoJson(const AudioInfo &a) {
    return {{"path", a.path}, {"title", a.title}, {"artist", a.artist}, {"album", a.album}, {"fileName", a.fileName}, {"durationMs", a.durationMs}};
}

std::string toolsDir(const Paths &p) {
#ifdef _WIN32
    return (fs::path(p.data) / "tools").string();
#else
    (void)p;
    return "";
#endif
}
} // namespace

namespace {
std::mutex pickedMutex;
std::set<std::string> picked;
} // namespace

void allowPickedPath(const std::string &path) {
    std::lock_guard<std::mutex> lock(pickedMutex);
    picked.insert(path);
}

void requirePicked(const std::string &path) {
    std::lock_guard<std::mutex> lock(pickedMutex);
    if (!picked.count(path)) throw std::runtime_error("That file wasn't picked in spotifyao's file picker");
}

bool isSoundCloudUrl(const std::string &url) {
    const std::string scheme = "https://";
    if (url.rfind(scheme, 0) != 0) return false;
    size_t end = url.find_first_of("/?#", scheme.size());
    std::string host = url.substr(scheme.size(), end == std::string::npos ? std::string::npos : end - scheme.size());
    for (char &c : host) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::string base = "soundcloud.com";
    if (host == base) return true;
    return host.size() > base.size() && host.compare(host.size() - base.size() - 1, base.size() + 1, "." + base) == 0;
}

void registerMediaRpc() {
    registerRpc("getPaths", [](const json &, RpcContext &ctx) -> json {
        return {{"music", ctx.store.paths().music}, {"data", ctx.store.paths().data}};
    });
    registerRpc("getSetting", [](const json &args, RpcContext &ctx) -> json {
        return ctx.store.readJson("settings.json").value(args.at(0).get<std::string>(), json());
    });
    registerRpc("setSetting", [](const json &args, RpcContext &ctx) -> json {
        ctx.store.update("settings.json", [&](json &s) { s[args.at(0).get<std::string>()] = args.at(1); });
        return true;
    });
    registerRpc("pickFiles", [](const json &args, RpcContext &) -> json {
        std::vector<std::string> picked = pickFiles(args.at(0).get<std::string>());
        for (const std::string &p : picked) allowPickedPath(p);
        return picked;
    });
    registerRpc("importFiles", [](const json &args, RpcContext &ctx) -> json {
        json out = json::array();
        const json &paths = args.at(0);
        for (const json &p : paths) requirePicked(p.get<std::string>());
        for (size_t i = 0; i < paths.size(); ++i) {
            out.push_back(infoJson(probeAudio(ctx.store.importFile(paths[i].get<std::string>()), ctx.store.paths())));
            ctx.progress(double(i + 1) / double(paths.size()));
        }
        return out;
    });
    registerRpc("toolsMissing", [](const json &, RpcContext &ctx) -> json {
        json missing = json::array();
        for (const char *t : {"yt-dlp", "ffmpeg", "ffprobe"})
            if (!findTool(t, ctx.store.paths())) missing.push_back(t);
        return missing;
    });
    registerRpc("downloadSoundCloud", [](const json &args, RpcContext &ctx) -> json {
        auto ytDlp = findTool("yt-dlp", ctx.store.paths());
        if (!isSoundCloudUrl(args.at(0).get<std::string>()))
            throw std::runtime_error("That doesn't look like a SoundCloud track link.");
        if (!ytDlp) throw std::runtime_error("yt-dlp isn't installed");
        return infoJson(downloadSoundCloud(args.at(0).get<std::string>(), ctx.store, *ytDlp, toolsDir(ctx.store.paths()), ctx.progress));
    });
    registerRpc("installTools", [](const json &, RpcContext &ctx) -> json {
#ifdef _WIN32
        fs::path dir = fs::path(ctx.store.paths().data) / "tools";
        fs::create_directories(dir);
        std::string ps =
            "$ErrorActionPreference='Stop'; $ProgressPreference='SilentlyContinue'; $d='" + dir.string() + "';"
            "Invoke-WebRequest 'https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe' -OutFile \"$d\\yt-dlp.exe\";"
            "$z=\"$d\\ffmpeg.zip\"; Invoke-WebRequest 'https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip' -OutFile $z;"
            "$x=\"$d\\ffmpeg-x\"; Expand-Archive $z $x -Force;"
            "Get-ChildItem $x -Recurse -Include ffmpeg.exe,ffprobe.exe | Copy-Item -Destination $d -Force;"
            "Remove-Item $z,$x -Recurse -Force";
        ctx.progress(0.05);
        std::string out;
        if (runAndWait({"powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps}, &out) != 0)
            throw std::runtime_error("Couldn't download yt-dlp and ffmpeg: " + out.substr(0, 300));
        return true;
#else
        (void)ctx;
        throw std::runtime_error("Install yt-dlp and ffmpeg with your package manager.");
#endif
    });
}
