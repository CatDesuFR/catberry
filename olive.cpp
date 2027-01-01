// catberry olive: puts Olive into your LarpCity folder, and opens it. Olive's launcher in
// the package unpacks the LarpCity zip and looks for what is missing (--add-larp, --needs).
// The game and LarpCity's own files are not included.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

#ifndef OLIVE_VERSION
#define OLIVE_VERSION "0"
#endif

namespace {

struct Fail : std::runtime_error {
    using std::runtime_error::runtime_error;
};

#ifdef _WIN32
const char *const kLauncher = "larpcity-launcher.exe";
#else
const char *const kLauncher = "larpcity-launcher";
#endif

std::string text(const fs::path &p) { return p.u8string(); }

fs::path env(const char *name) {
#ifdef _WIN32
    const wchar_t *v = _wgetenv(std::wstring(name, name + std::char_traits<char>::length(name)).c_str());
#else
    const char *v = std::getenv(name);
#endif
    return v ? fs::path(v) : fs::path();
}

fs::path self() {
#ifdef _WIN32
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, &name[0], DWORD(name.size())));
    return name;
#else
    return fs::read_symlink("/proc/self/exe");
#endif
}

// What the package brings: files/ (the ready programs), build.sh and olive.patch.
fs::path share() {
    if (fs::path p = env("OLIVE_SHARE"); !p.empty()) return p;
#ifdef _WIN32
    return self().parent_path() / "catberry-olive-files";
#else
    return self().parent_path().parent_path() / "share" / "catberry-olive";
#endif
}

fs::path configFile() {
#ifdef _WIN32
    return env("APPDATA") / "catberry" / "olive.conf";
#else
    fs::path dir = env("XDG_CONFIG_HOME");
    if (dir.empty()) dir = env("HOME") / ".config";
    return dir / "catberry" / "olive.conf";
#endif
}

bool isLarp(const fs::path &dir) { return fs::is_regular_file(dir / "bin" / "larp.exe"); }
bool isOlive(const fs::path &dir) {
    return isLarp(dir) && fs::is_regular_file(dir / kLauncher) && fs::is_regular_file(dir / "sdk" / "larp_mod.h");
}

// The folder itself, or the Larp folder in it.
fs::path larpIn(const fs::path &given) {
    if (!fs::is_directory(given)) throw Fail(text(given) + " is not a folder");
    fs::path dir = fs::canonical(given);
    if (!isLarp(dir) && isLarp(dir / "Larp")) dir /= "Larp";
    if (!isLarp(dir)) throw Fail(text(dir) + " is not a LarpCity folder: bin/larp.exe is not in it");
    return dir;
}

std::string readAll(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

fs::path savedFolder() {
    std::string line = readAll(configFile());
    line = line.substr(0, line.find('\n'));
    if (line.empty()) throw Fail("no Larp folder yet. Add yours with: catberry olive setup");
    const fs::path dir = fs::u8path(line);
    if (!isOlive(dir)) throw Fail("Olive is not in " + line + " any more. Run: catberry olive setup");
    return dir;
}

void use(const fs::path &given) {
    const fs::path dir = larpIn(given);
    if (!isOlive(dir)) throw Fail("Olive is not in " + text(dir) + " yet. Run: catberry olive setup FOLDER");
    if (text(dir).find('\n') != std::string::npos) throw Fail("a folder name with a line break cannot be used");
    fs::create_directories(configFile().parent_path());
    std::ofstream out(configFile(), std::ios::binary | std::ios::trunc);
    out << text(dir) << "\n";
    out.close();
    if (!out) throw Fail("could not write " + text(configFile()));
    std::cout << "Olive is in " << text(dir) << ". Open it with: catberry olive run\n";
}

// A whole file or none: written next to the old one, then put in its place.
void put(const fs::path &from, const fs::path &to) {
    fs::create_directories(to.parent_path());
    fs::path fresh = to;
    fresh += ".new";
    fs::copy_file(from, fresh, fs::copy_options::overwrite_existing);
    std::error_code ec;
    fs::rename(fresh, to, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(fresh, ignored);
        throw Fail("could not replace " + text(to) + ": " + ec.message() + ". Close the game and its launcher first.");
    }
}

void setEnv(const char *name, const fs::path &value) {
#ifdef _WIN32
    SetEnvironmentVariableW(std::wstring(name, name + std::char_traits<char>::length(name)).c_str(), value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

#ifdef _WIN32
// One argument as CommandLineToArgvW reads it back: a quote or the closing one may follow backslashes.
std::wstring quoted(const std::wstring &arg) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : arg) {
        if (c == L'"') out.append(slashes + 1, L'\\');
        slashes = c == L'\\' ? slashes + 1 : 0;
        out += c;
    }
    return out.append(slashes, L'\\') + L"\"";
}

HANDLE start(const fs::path &program, const std::vector<fs::path> &args, const fs::path &in, HANDLE output) {
    std::wstring line = quoted(program.wstring());
    for (const fs::path &a : args) line += L" " + quoted(a.wstring());
    STARTUPINFOW info{};
    info.cb = sizeof info;
    if (output) {
        info.dwFlags = STARTF_USESTDHANDLES;
        info.hStdOutput = info.hStdError = output;
    }
    PROCESS_INFORMATION made{};
    if (!CreateProcessW(program.c_str(), &line[0], nullptr, nullptr, output != nullptr, 0, nullptr, in.c_str(), &info, &made))
        throw Fail("could not open " + text(program) + " (error " + std::to_string(GetLastError()) + ")");
    CloseHandle(made.hThread);
    return made.hProcess;
}
#endif

// Olive's launcher in the package, for what it does without a window. It is no console
// program on Windows, so what it writes comes through a pipe.
int packaged(const std::vector<fs::path> &args) {
    const fs::path program = share() / "files" / kLauncher;
    if (!fs::exists(program)) throw Fail("Olive's files are missing; install it again: catberry install olive --reinstall");
    setEnv("OLIVE_COMMAND", self());
    std::cout << std::flush;
#ifdef _WIN32
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE in = nullptr, out = nullptr;
    if (!CreatePipe(&in, &out, &inherit, 0)) throw Fail("could not start " + text(program));
    SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
    const HANDLE child = start(program, args, fs::current_path(), out);
    CloseHandle(out);
    char part[4096];
    for (DWORD n = 0; ReadFile(in, part, sizeof part, &n, nullptr) && n > 0;) std::cout.write(part, n).flush();
    CloseHandle(in);
    WaitForSingleObject(child, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(child, &code);
    CloseHandle(child);
    return int(code);
#else
    std::vector<char *> list{const_cast<char *>(program.c_str())};
    for (const fs::path &a : args) list.push_back(const_cast<char *>(a.c_str()));
    list.push_back(nullptr);
    execv(program.c_str(), list.data());
    throw Fail("could not open " + text(program));
#endif
}

void setup(const fs::path &given) {
    const fs::path files = share() / "files", dir = larpIn(given);
    if (!isOlive(files)) throw Fail("Olive's files are missing; install it again: catberry install olive --reinstall");
    // Only the release Olive was made from has the right files around it.
    const std::string build = readAll(dir / "BUILD.txt");
    if (build.find("1.4.3") == std::string::npos && !fs::exists(dir / "OLIVE.txt"))
        throw Fail("Olive is made for LarpCity 1.4.3, and " + text(dir / "BUILD.txt") + " does not say that this is 1.4.3");
    for (const fs::path &program : {fs::path("bin") / "larp.exe", fs::path(kLauncher)}) {
        fs::path kept = dir / program;
        kept += ".original";
        if (fs::exists(dir / program) && !fs::exists(kept)) fs::copy_file(dir / program, kept);
    }
    for (const auto &entry : fs::recursive_directory_iterator(files))
        if (entry.is_regular_file()) put(entry.path(), dir / entry.path().lexically_relative(files));
    std::cout << "Olive is set up. Your settings, mods and saves were kept, and the replaced programs are *.original.\n";
    use(dir);
}

#ifndef _WIN32
bool onPath(const std::string &program) {
    std::string dirs = text(env("PATH"));
    for (size_t at = 0; at <= dirs.size();) {
        size_t end = dirs.find(':', at);
        if (end == std::string::npos) end = dirs.size();
        if (access((dirs.substr(at, end - at) + "/" + program).c_str(), X_OK) == 0) return true;
        at = end + 1;
    }
    return false;
}

// For people who would rather build the programs themselves.
void build(const fs::path &given) {
    const fs::path script = share() / "build.sh", dir = larpIn(given);
    if (!fs::exists(script)) throw Fail("the build files are missing; install olive again");
    std::string missing;
    for (const char *need : {"git", "cargo", "cargo-xwin", "clang", "lld", "python3", "dxc"})
        if (!onPath(need)) missing += std::string(" ") + need;
    if (!missing.empty()) throw Fail("building needs these programs first:" + missing);
    if (env("XWIN_ACCEPT_LICENSE") != "1") {
        std::cout << "Building downloads Microsoft's headers and libraries. Their licence: "
                     "https://go.microsoft.com/fwlink/?LinkId=2086102\nDo you accept it? [y/N] "
                  << std::flush;
        std::string answer;
        std::getline(std::cin, answer);
        std::cout << std::endl;
        if (answer != "y" && answer != "Y" && answer != "yes" && answer != "Yes") throw Fail("nothing was built");
        setenv("XWIN_ACCEPT_LICENSE", "1", 1);
    }
    if (env("CATBERRY_GUI") == "1") std::cout << "@catberry-progress -1 Building Olive (this takes a while)" << std::endl;
    const pid_t child = fork();
    if (child < 0) throw Fail("could not start the build");
    if (child == 0) {
        execlp("bash", "bash", script.c_str(), dir.c_str(), static_cast<char *>(nullptr));
        _exit(127);
    }
    int status = 0;
    while (waitpid(child, &status, 0) < 0) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) throw Fail("the build did not finish");
    use(dir);
}
#endif

void run(const std::vector<fs::path> &more) {
    fs::path dir;
    try {
        dir = savedFolder();
    } catch (const Fail &) {
        // Nothing to open yet: the launcher of the package asks for LarpCity first.
        dir = share() / "files";
        if (!fs::exists(dir / kLauncher)) throw;
        setEnv("OLIVE_ASK_LARP", "1");
    }
    const fs::path program = dir / kLauncher;
    setEnv("OLIVE_COMMAND", self());
#ifdef _WIN32
    CloseHandle(start(program, more, dir, nullptr));
#else
    fs::current_path(dir);
    std::vector<char *> args{const_cast<char *>(program.c_str())};
    for (const fs::path &a : more) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    execv(program.c_str(), args.data());
    throw Fail("could not open " + text(program));
#endif
}

const char *const kUsage = "Usage:\n"
                           "  catberry olive run          open Olive; the first time it asks for LarpCity\n"
                           "  catberry olive setup        find your LarpCity 1.4.3 and put Olive into it\n"
                           "  catberry olive setup FOLDER the same for this folder\n"
                           "  catberry olive setup ZIP [TO] unpack the LarpCity zip first (to Games/Larp)\n"
                           "  catberry olive needs [install] show, or install, what LarpCity needs\n"
                           "  catberry olive use FOLDER   choose another folder that has Olive\n"
                           "  catberry olive folder       print the folder in use\n"
#ifndef _WIN32
                           "  catberry olive build FOLDER the same as setup, but compiled on this PC\n"
#endif
                           "  catberry olive -v           print the version\n"
                           "\n"
                           "Neither the game nor LarpCity's files come with catberry.\n";

int command(const std::vector<fs::path> &args) {
    const std::string what = args.empty() ? "help" : text(args[0]);
    const std::vector<fs::path> more(args.begin() + (args.empty() ? 0 : 1), args.end());
    if (what == "run" || what == "gui") return run(more), 0;
    if (what == "folder") return std::cout << text(savedFolder()) << "\n", 0;
    if (what == "-v" || what == "--version" || what == "version") return std::cout << "catberry-olive " OLIVE_VERSION "\n", 0;
    if (what == "-h" || what == "--help" || what == "help") return std::cout << kUsage, 0;
    if (what == "setup" && (more.empty() || !fs::is_directory(more[0]))) {
        if (!more.empty() && !fs::exists(more[0])) throw Fail("there is no " + text(more[0]));
        std::vector<fs::path> ask{"--add-larp"};
        ask.insert(ask.end(), more.begin(), more.end());
        return packaged(ask);
    }
    if (what == "needs") {
        std::vector<fs::path> ask{"--needs"};
        ask.insert(ask.end(), more.begin(), more.end());
        return packaged(ask);
    }
    void (*act)(const fs::path &) = what == "setup" ? setup : what == "use" ? use : nullptr;
#ifndef _WIN32
    if (what == "build") act = build;
#endif
    if (!act) return std::cerr << kUsage, 2;
    if (more.size() != 1) throw Fail("give a folder: catberry olive " + what + " FOLDER");
    return act(more[0]), 0;
}

int guarded(const std::vector<fs::path> &args) {
    try {
        return command(args);
    } catch (const Fail &e) {
        std::cerr << "olive: " << e.what() << "\n";
    } catch (const fs::filesystem_error &e) {
        std::cerr << "olive: " << text(e.path1()) << ": " << e.code().message() << "\n";
    }
    return 1;
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    SetConsoleOutputCP(CP_UTF8);
#else
int main(int argc, char **argv) {
#endif
    return guarded(std::vector<fs::path>(argv + 1, argv + argc));
}
