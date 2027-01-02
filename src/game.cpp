#include "game.h"
#include "process.h"

#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {
const char *const kExe = "game_scarlett_master.exe";

// The file called `name` in `dir`, whatever its case.
fs::path fileIn(const fs::path &dir, const std::string &name) {
    std::error_code ec;
    if (fs::is_regular_file(dir / name, ec)) return dir / name;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (lower(text(it->path().filename())) == lower(name) && it->is_regular_file()) return it->path();
    return {};
}

// Of `<name attr="value">text</name>`; enough for the two small files read here.
std::string tagText(const std::string &xml, const std::string &name) {
    size_t a = xml.find("<" + name + ">");
    if (a == std::string::npos) return "";
    a += name.size() + 2;
    const size_t b = xml.find('<', a);
    return b == std::string::npos ? "" : trim(xml.substr(a, b - a));
}
std::string attribute(const std::string &xml, const std::string &tag, const std::string &name) {
    for (size_t a = xml.find("<" + tag); a != std::string::npos; a = xml.find("<" + tag, a + 1)) {
        const std::string one = xml.substr(a, xml.find('>', a) - a);
        for (size_t at = one.find(name + "=\""); at != std::string::npos; at = one.find(name + "=\"", at + 1)) {
            if (at && !isspace((unsigned char)one[at - 1])) continue;
            const size_t from = at + name.size() + 2;
            return one.substr(from, one.find('"', from) - from);
        }
    }
    return "";
}
std::string plain(std::string s) {
    for (auto &[from, to] : {std::pair<const char *, const char *>{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&amp;", "&"}})
        for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at++) s.replace(at, std::char_traits<char>::length(from), to);
    return s;
}
} // namespace

Game readGame(const fs::path &given) {
    std::error_code ec;
    if (given.empty() || !fs::is_directory(given, ec)) throw Fail("That folder does not exist.");
    Game g;
    for (const fs::path &dir : {given, given / "game", given / "Content", given / "Content" / "game"}) {
        g.exe = fileIn(dir, kExe);
        if (!g.exe.empty()) break;
    }
    if (g.exe.empty()) throw Fail("The game is not in that folder: " + std::string(kExe) + " is missing. Choose the folder that has it.");
    g.exe = fs::canonical(g.exe, ec);
    if (ec) throw Fail("That folder cannot be read.");
    g.dir = g.exe.parent_path();
    fs::path manifest = fileIn(g.dir, "appxmanifest.xml");
    if (manifest.empty()) manifest = fileIn(g.dir.parent_path(), "appxmanifest.xml");
    const std::string xml = readOrEmpty(manifest, 4 << 20);
    for (std::string name : {tagText(xml, "DisplayName"), attribute(xml, "uap:VisualElements", "DisplayName"), text(given.filename())})
        if (g.title.empty() && !name.empty() && !startsWith(name, "ms-resource:") && isUtf8(name)) g.title = plain(name);
    g.version = attribute(xml, "Identity", "Version");
    if (!isUtf8(g.version)) g.version.clear();
    // As the engine reads it: eight hexadecimal digits, zero without the file.
    std::string digits = tagText(readOrEmpty(fileIn(g.dir, "MicrosoftGame.config"), 4 << 20), "TitleId");
    if (startsWith(lower(digits), "0x")) digits = digits.substr(2);
    unsigned long long id = 0;
    if (!digits.empty() && digits.size() <= 8 && digits.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) id = std::stoull(digits, nullptr, 16);
    char b[16];
    std::snprintf(b, sizeof b, "%08llX", id);
    g.id = b;
    return g;
}

static void below(const fs::path &dir, int levels, std::vector<Game> &out) {
    std::error_code ec;
    for (const fs::path &d : {dir, dir / "Content"})
        if (!fileIn(d, kExe).empty() || !fileIn(d / "game", kExe).empty()) {
            try { out.push_back(readGame(d)); } catch (const Fail &) {}
            return;
        }
    if (!levels) return;
    std::vector<fs::path> dirs;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        // Links in a Wine folder lead to the whole PC.
        if (it->symlink_status(e).type() == fs::file_type::directory && text(it->path().filename()) != "windows") dirs.push_back(it->path());
    }
    std::sort(dirs.begin(), dirs.end());
    for (auto &d : dirs) below(d, levels - 1, out);
}

std::vector<Game> findGamesUnder(const std::vector<fs::path> &roots) {
    std::vector<Game> out;
    std::error_code ec;
    for (auto &r : roots) if (fs::is_directory(r, ec)) below(r, 3, out);
    return out;
}

std::vector<Game> findGames() {
    std::vector<fs::path> roots;
#ifdef _WIN32
    for (char c = 'C'; c <= 'Z'; c++)
        for (const char *name : {"XboxGames", "Games"}) roots.push_back(std::string(1, c) + ":\\" + name);
#else
    std::error_code ec;
    const std::string user = envText("USER");
    for (const fs::path &mount : {fs::path("/mnt"), fs::path("/media") / user, fs::path("/run/media") / user})
        for (fs::directory_iterator it(mount, ec), end; !ec && it != end; it.increment(ec))
            for (const char *name : {"XboxGames", "Games"}) roots.push_back(it->path() / name);
    roots.push_back(env("HOME") / "Games");
#endif
    return findGamesUnder(roots);
}

std::string makerName(Maker m) { return m == Maker::Nvidia ? "NVIDIA" : m == Maker::Amd ? "AMD" : m == Maker::Intel ? "Intel" : "Unknown card"; }

Card findCard() {
    Card best;
    auto offer = [&](const Card &c) {
        // The card of its own counts, not the one in the processor.
        auto rank = [](const Card &x) { return (x.maker == Maker::Nvidia ? 3 : x.maker == Maker::Amd ? 2 : x.maker == Maker::Intel ? 1 : 0) * 1000000 + x.memoryMb; };
        if (rank(c) > rank(best)) best = c;
    };
    auto maker = [](const std::string &vendor) { return vendor == "10de" ? Maker::Nvidia : vendor == "1002" ? Maker::Amd : vendor == "8086" ? Maker::Intel : Maker::Unknown; };
#ifdef _WIN32
    HKEY all;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}", 0, KEY_READ, &all) == ERROR_SUCCESS) {
        wchar_t name[64];
        for (DWORD i = 0, n = 64; RegEnumKeyExW(all, i, name, &n, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, n = 64) {
            wchar_t text_[512] = L"";
            DWORD size = sizeof text_ - 2;
            Card c;
            if (RegGetValueW(all, name, L"MatchingDeviceId", RRF_RT_REG_SZ, nullptr, text_, &size) != ERROR_SUCCESS) continue;
            const std::string id = lower(text(fs::path(text_)));
            const size_t at = id.find("ven_");
            if (at == std::string::npos) continue;
            c.maker = maker(id.substr(at + 4, 4));
            size = sizeof text_ - 2;
            if (RegGetValueW(all, name, L"DriverDesc", RRF_RT_REG_SZ, nullptr, text_, &size) == ERROR_SUCCESS) c.name = text(fs::path(text_));
            unsigned long long memory = 0;
            size = sizeof memory;
            if (RegGetValueW(all, name, L"HardwareInformation.qwMemorySize", RRF_RT_ANY, nullptr, &memory, &size) == ERROR_SUCCESS) c.memoryMb = int(memory >> 20);
            offer(c);
        }
        RegCloseKey(all);
    }
#else
    std::error_code ec;
    for (fs::directory_iterator it("/sys/class/drm", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = text(it->path().filename());
        if (!startsWith(name, "card") || name.find('-') != std::string::npos) continue;
        auto read = [&](const char *f) {  // files in /sys have no size
            std::string s;
            if (FILE *in = std::fopen((it->path() / "device" / f).c_str(), "r")) {
                char b[64] = "";
                if (std::fgets(b, sizeof b, in)) s = trim(b);
                std::fclose(in);
            }
            return s;
        };
        Card c;
        const std::string vendor = read("vendor");
        c.maker = maker(vendor.size() > 2 ? vendor.substr(2) : "");
        c.name = makerName(c.maker);
        if (c.maker == Maker::Amd) c.memoryMb = int(std::strtoull(read("mem_info_vram_total").c_str(), nullptr, 10) >> 20);
        offer(c);
    }
    std::string said;
    Start ask;
    ask.argv = {"nvidia-smi", "--query-gpu=name,memory.total", "--format=csv,noheader,nounits"};
    try {
        if (best.maker == Maker::Nvidia && capture(ask, said)) {
            const std::string line = said.substr(0, said.find('\n'));
            const size_t comma = line.rfind(',');
            if (comma != std::string::npos) best.name = trim(line.substr(0, comma)), best.memoryMb = std::atoi(line.c_str() + comma + 1);
        }
    } catch (const Fail &) {}
#endif
    return best;
}
