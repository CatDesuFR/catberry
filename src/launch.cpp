#include "launch.h"

#include "settings.h"

#include <algorithm>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#endif

bool gameRunning() {
#ifdef _WIN32
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    bool found = false;
    for (BOOL more = Process32FirstW(all, &e); more && !found; more = Process32NextW(all, &e)) found = lstrcmpiW(e.szExeFile, L"larp.exe") == 0;
    CloseHandle(all);
    return found;
#else
    std::error_code ec;
    for (fs::directory_iterator it("/proc", ec), end; !ec && it != end; it.increment(ec)) {
        if (!isdigit((unsigned char)it->path().filename().string()[0])) continue;
        std::ifstream in(it->path() / "cmdline", std::ios::binary);
        std::string line((std::istreambuf_iterator<char>(in)), {});
        if (line.find("larp.exe") == std::string::npos) continue;
        const auto words = split(line, '\0');
        if (std::any_of(words.begin(), words.end(), [](auto &w) { return endsWith(w, "larp.exe"); }) && std::find(words.begin(), words.end(), "run") != words.end()) return true;
    }
    return false;
#endif
}

Start gameStart(const Paths &p, const Game &g, const HowToStart &how) {
    Start s;
    s.in = p.engine;
    std::vector<std::string> game;
    if (how.skipIntro) game.push_back("-skipToIIS");
    for (auto &m : how.more) game.push_back(m);
    // The engine's own list of frame limits has steps; a typed number goes in beside it.
    std::string rate;
    try { rate = Lines(Lines::Settings, p.data / (g.id.empty() ? "00000000" : g.id) / "settings.ini").get("frame_rate"); } catch (const Fail &) {}
    const Option *listed = settingsList().find("frame_rate");
    if (!typedRate("frame_rate", rate) || std::any_of(listed->values.begin(), listed->values.end(), [&](auto &v) { return v.first == rate; })) rate.clear();
#ifdef _WIN32
    s.unsetPrefixes = {"LARP_"};
    const fs::path bin = p.engine / "bin";
    std::string frame = "menu", budget;
    bool section = false;
    for (std::string line : split(readOrEmpty(p.options(), 1 << 20), '\n')) {
        line = trim(line.substr(0, line.find_first_of(";#")));
        if (startsWith(line, "[")) section = true;
        const size_t eq = line.find('=');
        if (section || eq == std::string::npos) continue;
        const std::string key = lower(trim(line.substr(0, eq))), value = lower(trim(line.substr(eq + 1)));
        if (key == "frame_rate" && !value.empty()) frame = value;
        if (key == "stream_budget" && value != "default" && value.find_first_not_of("0123456789") == std::string::npos) budget = value;
    }
    s.set = {{"LARP_CACHE_DIR", text(p.engine / "cache")}, {"LARP_DATA_DIR", text(p.engine / "data")}, {"LARP_DLSS_PATH", text(bin / "dlss")},
             {"LARP_FSR_PATH", text(bin / "fsr")}, {"LARP_DS_TRIGGERS", "1"}, {"LARP_PROMPTS", "auto"}, {"LARP_TRAINER", "1"}};
    if (frame != "menu") s.set["LARP_FRAME_RATE"] = frame;
    else if (!rate.empty()) s.set["LARP_FRAME_RATE"] = rate;
    for (auto &line : split(readOrEmpty(p.variables, 1 << 20), '\n')) {
        const std::string l = trim(line);
        const size_t eq = l.find('=');
        if (eq == std::string::npos || !eq || l[0] == '#' || l[0] == ';') continue;
        const std::string name = trim(l.substr(0, eq)), value = trim(l.substr(eq + 1));
        if (value.empty()) s.set.erase(name);
        else s.set[name] = (name == "LARP_DATA_DIR" || name == "LARP_CACHE_DIR") ? text(p.engine / path8(value)) : value;
    }
    s.argv = {text(bin / "larp.exe"), "run", text(g.exe), "--execute"};
    if (how.seriesS) s.argv.insert(s.argv.end(), {"--console", "series-s"});
    if (!budget.empty()) s.argv.insert(s.argv.end(), {"--stream-budget", budget});
    if (!game.empty()) s.argv.push_back("--");
    s.argv.insert(s.argv.end(), game.begin(), game.end());
    s.log = p.log;
#else
    s.argv = {"bash", (p.engine / "linux" / "run.sh").string(), "--no-tail", g.exe.string(), "--", "--console", how.seriesS ? "series-s" : "series-x"};
    if (!game.empty()) s.argv.push_back("--");
    s.argv.insert(s.argv.end(), game.begin(), game.end());
    if (!rate.empty() && envText("LARP_FRAME_RATE").empty()) s.set["LARP_FRAME_RATE"] = rate;
    s.set["PATH"] = envText("PATH") + ":" + envText("HOME") + "/.local/bin";
    s.log = p.own / "start.log";  // what the script says; the game writes p.log
#endif
    return s;
}

std::string logTail(const Paths &p, size_t bytes) {
    std::string out;
    for (const fs::path &file : {p.own / "start.log", p.log}) {
        std::ifstream in(file, std::ios::binary);
        if (!in) continue;
        in.seekg(0, std::ios::end);
        const std::streamoff size = in.tellg();
        in.seekg(size > std::streamoff(bytes) ? size - std::streamoff(bytes) : std::streamoff(0));
        std::string part((std::istreambuf_iterator<char>(in)), {});
        if (size > std::streamoff(bytes)) part = part.substr(std::min(part.size(), part.find('\n') + 1));
        if (!trim(part).empty()) out += part + "\n";
    }
    // Colours of a terminal and bytes that are no text are left out.
    std::string clean;
    for (size_t i = 0; i < out.size(); i++) {
        if (out[i] == '\x1b') { while (i + 1 < out.size() && !isalpha((unsigned char)out[i])) i++; continue; }
        if ((unsigned char)out[i] >= 32 || out[i] == '\n' || out[i] == '\t') clean += out[i];
    }
    if (!isUtf8(clean)) for (char &c : clean) if ((unsigned char)c > 126) c = '?';
    return clean;
}

std::string whyEnded(const Paths &p, int code) {
    const std::string log = logTail(p);
    // The engine's own word counts: Proton returns 0 for a crash too.
    const size_t at = log.rfind("[larp exited with code ");
    if (at != std::string::npos) code = std::atoi(log.c_str() + at + 23);
    if (code == 0) return "";
    std::string last;
    for (auto &line : split(log, '\n')) {
        const std::string l = lower(line);
        if (l.find("error") != std::string::npos || l.find("fatal") != std::string::npos || l.find("panicked") != std::string::npos) last = trim(line);
    }
    return "The game ended with code " + std::to_string(code) + "." + (last.empty() ? "" : " " + last.substr(0, 400));
}
