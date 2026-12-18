#include "shortcuts.h"

#include "paths.h"
#include "proc.h"
#include "util.h"

#include <json.hpp>

#include <cstdio>
#include <filesystem>
#include <optional>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
using nlohmann::json;

#ifdef _WIN32
void restoreRegistry(const json &rec);
#endif

namespace {
std::string readFile(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeFile(const fs::path &p, const std::string &s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc) << s;
}

std::vector<std::string> splitWords(const std::string &s) {
    std::istringstream in(s);
    std::vector<std::string> w;
    for (std::string t; in >> t;) w.push_back(t);
    return w;
}

// The arguments an Exec= line gives Spotify itself, without the program
// (and, for Flatpak, without flatpak's own options, the app id and @@ markers).
std::vector<std::string> spotifyArgs(const std::string &exec) {
    std::vector<std::string> w = splitWords(exec), out;
    if (w.empty()) return out;
    size_t i = 1;
    std::string prog = w[0];
    if (prog.size() >= 7 && prog.compare(prog.size() - 7, 7, "flatpak") == 0) {
        while (i < w.size() && (w[i] == "run" || w[i].rfind("-", 0) == 0)) ++i;
        ++i; // the app id
    }
    for (; i < w.size(); ++i)
        if (w[i] != "@@u" && w[i] != "@@") out.push_back(w[i]);
    return out;
}

// The program part of an Exec= line (for Flatpak: flatpak, its options and the
// app id, without --file-forwarding, which needs the @@ markers).
std::vector<std::string> spotifyProgram(const std::string &exec) {
    std::vector<std::string> w = splitWords(exec), out;
    if (w.empty()) return out;
    out.push_back(w[0]);
    size_t i = 1;
    if (w[0].size() >= 7 && w[0].compare(w[0].size() - 7, 7, "flatpak") == 0) {
        for (; i < w.size() && (w[i] == "run" || w[i].rfind("-", 0) == 0); ++i)
            if (w[i] != "--file-forwarding") out.push_back(w[i]);
        if (i < w.size()) out.push_back(w[i]);
    }
    return out;
}

std::string shellQuote(const std::string &s) {
    std::string out = "'";
    for (char c : s) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

fs::path setupRecord(const SetupEnv &env) { return fs::path(env.dataDir) / "setup.json"; }

// Remembers a file's current state before we change it.
void recordFile(json &rec, const fs::path &p) {
    json entry = {{"path", p.string()}};
    if (fs::exists(p)) entry["previous"] = base64Encode(readFile(p));
    else entry["previous"] = nullptr;
    rec["files"].push_back(entry);
}

std::string base64Decode(const std::string &in) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::string out;
    int bits = 0, acc = 0;
    for (char c : in) {
        int v = val(c);
        if (v < 0) continue;
        acc = acc << 6 | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((acc >> bits) & 0xFF);
        }
    }
    return out;
}

#ifndef _WIN32
std::string fallbackEntry(const Spotify &s) {
    std::string icon = s.kind == SpotifyKind::FlatpakUser || s.kind == SpotifyKind::FlatpakSystem ? "com.spotify.Client" : "spotify-client";
    return "[Desktop Entry]\nType=Application\nName=Spotify\nGenericName=Music Player\nIcon=" + icon +
           "\nExec=spotify %U\nTerminal=false\nMimeType=x-scheme-handler/spotify;\nCategories=Audio;Music;Player;AudioVideo;\n"
           "StartupWMClass=spotify\n";
}
#endif
} // namespace

std::string makeDesktopEntry(const std::string &original, const std::string &launcherPath) {
    std::istringstream in(original);
    std::string out;
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("TryExec=", 0) == 0) continue;
        if (line.rfind("Exec=", 0) == 0) {
            // Runs spotifyao if it is still there, else Spotify itself, so the
            // entry keeps working if spotifyao is removed without "remove"
            // (a package manager, or the launcher's uninstall of everything).
            std::string orig = line.substr(5);
            std::vector<std::string> args = spotifyArgs(orig);
            std::string fallback;
            for (const auto &w : spotifyProgram(orig)) fallback += (fallback.empty() ? "" : " ") + shellQuote(w);
            // Inside a quoted Exec argument, " and $ are written \\" and \\$.
            const std::string q = "\\\\\"", d = "\\\\$";
            line = "Exec=sh -c \"if [ -x " + q + d + "0" + q + " ]; then exec " + q + d + "0" + q + " launch " + q + d + "@" + q +
                   "; fi; exec " + fallback + " " + q + d + "@" + q + "\" " + launcherPath;
            for (const auto &a : args) line += " " + a;
        }
        out += line + "\n";
    }
    return out;
}

#ifndef _WIN32
SetupEnv realSetupEnv() {
    std::string home = homeDir();
    return {home,
            defaultPaths().data,
            selfExePath(),
            {home + "/.local/share/flatpak/exports/share/applications", "/var/lib/flatpak/exports/share/applications",
             "/var/lib/snapd/desktop/applications", "/usr/local/share/applications", "/usr/share/applications"}};
}

bool setupShortcuts(const Spotify &s, const SetupEnv &env) {
    if (fs::exists(setupRecord(env))) removeShortcuts(env);
    std::string original;
    for (const auto &dir : env.appDirs) {
        fs::path p = fs::path(dir) / s.desktopFile;
        if (fs::exists(p)) {
            original = readFile(p);
            break;
        }
    }
    if (original.empty()) original = fallbackEntry(s);

    json rec = {{"files", json::array()}};
    fs::path entry = fs::path(env.home) / ".local/share/applications" / s.desktopFile;
    recordFile(rec, entry);
    fs::path autostart = fs::path(env.home) / ".config/autostart" / s.desktopFile;
    bool hasAutostart = fs::exists(autostart);
    if (hasAutostart) recordFile(rec, autostart);
    // Write the record first, so a failure halfway can still be undone.
    writeFile(setupRecord(env), rec.dump(2));

    writeFile(entry, makeDesktopEntry(original, env.launcher));
    if (hasAutostart) writeFile(autostart, makeDesktopEntry(readFile(autostart), env.launcher));
    return true;
}
#endif

bool removeShortcuts(const SetupEnv &env) {
    fs::path recPath = setupRecord(env);
    if (!fs::exists(recPath)) return true;
    json rec = json::parse(readFile(recPath), nullptr, false);
    bool ok = true;
    if (rec.is_object()) {
        for (const json &f : rec.value("files", json::array())) {
            fs::path p = f.value("path", "");
            std::error_code ec;
            if (f["previous"].is_null()) fs::remove(p, ec);
            else writeFile(p, base64Decode(f["previous"].get<std::string>()));
            if (ec) ok = false;
        }
#ifdef _WIN32
        restoreRegistry(rec);
#endif
    }
    std::error_code ec;
    fs::remove(recPath, ec);
    return ok;
}

#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace {
std::wstring wide(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
std::string utf8(const std::wstring &w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
std::string knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::string out;
    if (SHGetKnownFolderPath(id, 0, nullptr, &p) == S_OK) out = utf8(p);
    CoTaskMemFree(p);
    return out;
}
bool makeShortcut(const fs::path &lnk, const std::string &target, const std::string &args, const std::string &icon) {
    IShellLinkW *link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void **>(&link))))
        return false;
    link->SetPath(wide(target).c_str());
    link->SetArguments(wide(args).c_str());
    link->SetDescription(L"Spotify (with spotifyao)");
    if (!icon.empty()) link->SetIconLocation(wide(icon).c_str(), 0);
    IPersistFile *file = nullptr;
    bool ok = SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file)));
    if (ok) {
        fs::create_directories(lnk.parent_path());
        ok = SUCCEEDED(file->Save(lnk.wstring().c_str(), TRUE));
        file->Release();
    }
    link->Release();
    return ok;
}
// HKCU values: read (nullopt if missing), set, delete.
std::optional<std::string> regGet(const std::string &key, const std::string &name) {
    wchar_t buf[2048];
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, wide(key).c_str(), name.empty() ? nullptr : wide(name).c_str(), RRF_RT_REG_SZ,
                     nullptr, buf, &size) != ERROR_SUCCESS)
        return std::nullopt;
    return utf8(buf);
}
void regSet(const std::string &key, const std::string &name, const std::string &value) {
    std::wstring v = wide(value);
    RegSetKeyValueW(HKEY_CURRENT_USER, wide(key).c_str(), name.empty() ? nullptr : wide(name).c_str(), REG_SZ, v.c_str(),
                    static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t)));
}
void regDelete(const std::string &key, const std::string &name) {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, wide(key).c_str(), name.empty() ? nullptr : wide(name).c_str());
}
void recordReg(json &rec, const std::string &key, const std::string &name) {
    auto prev = regGet(key, name);
    rec["registry"].push_back({{"key", key}, {"name", name}, {"previous", prev ? json(*prev) : json(nullptr)}});
}
const char *kRun = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const char *kUri = "Software\\Classes\\spotify\\shell\\open\\command";
} // namespace

void restoreRegistry(const json &rec) {
    for (const json &r : rec.value("registry", json::array())) {
        std::string key = r.value("key", ""), name = r.value("name", "");
        if (r["previous"].is_null()) regDelete(key, name);
        else regSet(key, name, r["previous"].get<std::string>());
    }
}

SetupEnv realSetupEnv() { return {homeDir(), defaultPaths().data, selfExePath(), {}}; }

bool setupShortcuts(const Spotify &s, const SetupEnv &env) {
    if (fs::exists(setupRecord(env))) removeShortcuts(env);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::string exe = s.command.empty() ? "" : s.command[0];
    fs::path startLnk = fs::path(knownFolder(FOLDERID_Programs)) / "Spotify.lnk";
    fs::path deskLnk = fs::path(knownFolder(FOLDERID_Desktop)) / "Spotify.lnk";
    json rec = {{"files", json::array()}, {"registry", json::array()}};
    recordFile(rec, startLnk);
    bool desktop = fs::exists(deskLnk);
    if (desktop) recordFile(rec, deskLnk);
    recordReg(rec, kUri, "");
    bool autostart = regGet(kRun, "Spotify").has_value();
    if (autostart) {
        recordReg(rec, kRun, "Spotify");
        recordReg(rec, kRun, "spotifyao");
    }
    writeFile(setupRecord(env), rec.dump(2));

    bool ok = makeShortcut(startLnk, env.launcher, "launch", exe);
    if (desktop) ok = makeShortcut(deskLnk, env.launcher, "launch", exe) && ok;
    regSet(kUri, "", "\"" + env.launcher + "\" launch \"%1\"");
    if (autostart) {
        regDelete(kRun, "Spotify");
        regSet(kRun, "spotifyao", "\"" + env.launcher + "\" launch --minimized");
    }
    CoUninitialize();
    return ok;
}
#endif

int runSetup() {
    auto s = findSpotify(realFindEnv());
    if (!s) {
        std::fprintf(stderr, "Spotify isn't installed. Install Spotify, then run: catberry install spotifyao --reinstall\n");
        return 1;
    }
    SetupEnv env = realSetupEnv();
    if (!setupShortcuts(*s, env)) {
        std::fprintf(stderr, "Couldn't replace Spotify's shortcut.\n");
        return 1;
    }
#ifndef _WIN32
    runAndWait({"sh", "-c", "command -v update-desktop-database >/dev/null && update-desktop-database \"$HOME/.local/share/applications\""});
#endif
    std::printf("spotifyao is set up for %s Spotify: open Spotify as usual to get Import, SoundCloud, local songs and local edits.\n",
                kindName(s->kind));
    if (spotifyRunning(*s)) std::printf("Reopen Spotify to get spotifyao's features.\n");
    return 0;
}

int runRemove() {
    SetupEnv env = realSetupEnv();
    bool ok = removeShortcuts(env);
#ifndef _WIN32
    runAndWait({"sh", "-c", "command -v update-desktop-database >/dev/null && update-desktop-database \"$HOME/.local/share/applications\""});
#endif
    std::printf(ok ? "Spotify's normal shortcut is back.\n" : "Some of Spotify's shortcuts couldn't be put back.\n");
    return ok ? 0 : 1;
}
