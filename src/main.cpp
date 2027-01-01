// catberry - the launcher for the catberry tools. Each tool is its own
// program, installed separately next to this one:
//   catberry ac ...                     runs catberry-ac ...
//   catberry mtools ...                 runs catberry-mtools ...
//   catberry -config/-configload/...    runs catberry-mtools -config/...

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "args.h"
#include "manage.h"
#include "process.h"
#include "tools.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

namespace {

void usage(FILE *out) {
    std::fprintf(out,
                 "catberry %s\n"
                 "\n"
                 "usage:\n"
                 "  catberry -help                  show this help\n"
                 "  catberry -v                     print the versions of catberry and its tools\n"
                 "  catberry -gui                   open the catberry window: install, update and open the tools\n"
                 "\n"
                 "  catberry install TOOL [VERSION] install a tool, or another version of it (default: latest)\n"
                 "                                  TOOL is ac, mtools, roofce, cbmm, vskm, scan, spotifyao, chablis,\n"
                 "                                  olive or catberry; add --reinstall\n"
                 "                                  to install the same version again\n"
                 "  catberry uninstall TOOL         remove a tool, then choose whether to keep its settings\n"
                 "  catberry update [TOOL]          update everything installed, or one tool, to the newest version\n"
                 "  catberry versions TOOL          list the published versions of a tool\n"
                 "                                  (also: catberry TOOL install / uninstall / versions / update)\n"
                 "\n"
                 "  catberry ac gui                 open the autoclicker\n"
                 "  catberry ac -v                  print the autoclicker version\n"
                 "  catberry mtools gui             open the macro recorder\n"
                 "  catberry mtools -v              print the macro recorder version\n"
                 "  catberry -config NAME KEYS HOTKEY COUNT\n"
                 "                                  save a hotkey macro, eg: -config EasyEdit E,LMB F6 1\n"
                 "  catberry -configload NAME       start a saved macro in the background\n"
                 "  catberry -configunload [NAME]   stop one loaded macro, or all of them\n"
                 "  catberry -quickpick NAME HOTKEY [GAP_MS]\n"
                 "                                  pick the points of a quick click, eg: -quickpick Farm F7 0.1\n"
                 "  catberry -quickload NAME        start a saved quick click in the background\n"
                 "  catberry -quickunload [NAME]    stop one loaded quick click, or all of them\n"
                 "  catberry roofce gui             open the wallpaper manager (Linux, Wayland)\n"
                 "  catberry roofce -v              print the wallpaper manager version\n"
                 "  catberry cbmm load              put Catberry's Mod Menu into Geometry Dash (Geode)\n"
                 "  catberry cbmm unload            take it out of Geometry Dash again\n"
                 "  catberry cbmm status            show whether it is loaded\n"
                 "  catberry cbmm -v                print the mod menu version\n"
                 "  catberry vskm -list             list the Vencord plugins for Vesktop (Linux)\n"
                 "  catberry vskm load NAME         switch a plugin on (MF, TS, ACA or OD)\n"
                 "  catberry vskm unload NAME       switch it off (or: unload all)\n"
                 "  catberry vskm -v                print the plugins' version\n"
                 "  catberry scan GAME              PC check for cheats (Windows): GAME is roblox, cs2 or ezac\n"
                 "                                  (Easy Anti-Cheat games); writes a signed results_scan_<id>.txt\n"
                 "  catberry scan verify FILE       check a results file was not edited\n"
                 "  catberry chablis run            open Chablis (Linux, uses Sober for Roblox)\n"
                 "  catberry chablis launch         start Roblox with your Chablis settings\n"
                 "  catberry chablis -v             print the Chablis version\n"
                 "  catberry olive run              open Olive, the launcher for LarpCity (Linux)\n"
                 "  catberry olive use FOLDER       say where the Larp folder with Olive is\n"
                 "  catberry olive -v               print the Olive version\n"
                 "\n"
                 "Releases: %s/releases\n",
                 kVersion, kRepo);
}

#ifdef _WIN32


// Windows passes one command line; quote arguments the way the C runtime
// splits them again.
std::string quote(const std::string &arg) {
    if (!arg.empty() && arg.find_first_of(" \t\"") == std::string::npos) return arg;
    std::string out = "\"";
    size_t slashes = 0;
    for (char c : arg) {
        if (c == '\\') {
            ++slashes;
            continue;
        }
        out.append(c == '"' ? slashes * 2 + 1 : slashes, '\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, '\\');
    return out + "\"";
}

// Runs the tool and waits for it, so the terminal behaves as if the tool
// had been started directly.
int runTool(const std::string &path, int argc, char **argv) {
    std::string command = quote(path);
    for (int i = 0; i < argc; ++i) command += " " + quote(argv[i]);
    STARTUPINFOA startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION info{};
    if (!CreateProcessA(path.c_str(), &command[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &info)) {
        std::fprintf(stderr, "catberry: cannot start %s\n", path.c_str());
        return 1;
    }
    // Ctrl+C reaches the tool through the shared console; the launcher
    // just keeps waiting for it.
    SetConsoleCtrlHandler(nullptr, TRUE);
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    CloseHandle(info.hThread);
    return static_cast<int>(code);
}


#else


// Replaces this process with the tool, so signals, exit codes and the
// background processes of -configload work exactly as if it was run directly.
int runTool(const std::string &path, int argc, char **argv) {
    std::string name = path.substr(path.rfind('/') + 1);
    char **args = new char *[argc + 2];
    args[0] = &name[0];
    for (int i = 0; i < argc; ++i) args[i + 1] = argv[i];
    args[argc + 1] = nullptr;
    execv(path.c_str(), args);
    std::fprintf(stderr, "catberry: cannot start %s: %s\n", path.c_str(), std::strerror(errno));
    return 1;
}


#endif

int dispatch(const Tool &tool, int argc, char **argv) {
    std::string path = findTool(tool.program);
    if (path.empty()) {
        std::fprintf(stderr,
                     "catberry: %s is not installed.\n"
                     "Install it with: catberry install %s\n",
                     tool.name, tool.name);
        return 1;
    }
    return runTool(path, argc, argv);
}

int printVersions() {
    std::printf("catberry %s\n", kVersion);
    for (const Tool &tool : kTools) {
        if (std::string(tool.name) == "catberry") continue;
#ifndef _WIN32
        if (std::string(tool.name) == "scan") continue; // Windows only
#else
        if (std::string(tool.name) == "chablis" || std::string(tool.name) == "olive") continue; // Linux only
#endif
        std::string path = findTool(tool.program);
        std::string version = path.empty() ? "" : toolVersion(path);
        std::printf("  %-7s %s\n", tool.name, path.empty() ? "not installed" : version.empty() ? "?" : version.c_str());
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    removeOldLauncher();
    // From the window, output goes to a pipe: send each line as it's written,
    // so it shows up in order with what the package manager prints.
    if (const char *gui = std::getenv("CATBERRY_GUI"); gui && std::string(gui) == "1") {
#ifdef _WIN32
        std::setvbuf(stdout, nullptr, _IONBF, 0);
#else
        std::setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    }
    Command command = parseCommand(argc, argv);
#ifndef _WIN32
    if (command.tool == "scan" && command.kind != Command::ListVersions && command.kind != Command::Help) {
        std::fprintf(stderr, "scan is Windows only (a PC check for Roblox, CS2 and Easy Anti-Cheat games).\n");
        return 1;
    }
#endif
#ifdef _WIN32
    if (command.tool == "chablis" && command.kind == Command::RunTool) {
        std::fprintf(stderr, "Chablis is currently available on Linux.\n");
        return 1;
    }
    if (command.tool == "olive" && command.kind == Command::RunTool) {
        std::fprintf(stderr, "Olive is Linux-only.\n");
        return 1;
    }
#endif
    switch (command.kind) {
    case Command::Help:
        usage(stdout);
        return 0;
    case Command::Versions_:
        return printVersions();
    case Command::Gui:
        if (startGui()) return 0;
        std::fprintf(stderr, "catberry-gui isn't installed. It comes with the catberry package"
#ifdef _WIN32
                             " (catberry-windows.zip: run install.bat again)"
#endif
                             ".\n");
        return 1;
    case Command::Install:
        return installTool(command.tool, command.version, command.reinstall);
    case Command::Uninstall:
        return uninstallTool(command.tool);
    case Command::ListVersions:
        return listVersions(command.tool);
    case Command::Update:
        return updateTools(command.tool);
    case Command::RunTool:
        for (const Tool &tool : kTools)
            if (command.tool == tool.name)
                return dispatch(tool, argc - command.toolArgStart, argv + command.toolArgStart);
        break;
    default:
        break;
    }

    if (argc > 1) std::fprintf(stderr, "catberry: unknown command '%s'\n\n", argv[1]);
    usage(stderr);
    return 2;
}
