#include "process.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>

namespace {
// Windows passes one command line; quote arguments the way the C runtime
// splits them again.
std::string quoteArg(const std::string &arg) {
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

std::string commandLine(const std::vector<std::string> &argv) {
    std::string line;
    for (const std::string &a : argv) line += (line.empty() ? "" : " ") + quoteArg(a);
    return line;
}
} // namespace

int runProgram(const std::vector<std::string> &argv) {
    std::string line = commandLine(argv);
    STARTUPINFOA startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION info{};
    if (!CreateProcessA(nullptr, &line[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &info)) return 127;
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    CloseHandle(info.hThread);
    return static_cast<int>(code);
}

bool captureOutput(const std::vector<std::string> &argv, std::string &out) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE readEnd, writeEnd;
    if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) return false;
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
    std::string line = commandLine(argv);
    STARTUPINFOA startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = writeEnd;
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION info{};
    BOOL started = CreateProcessA(nullptr, &line[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                                  &startup, &info);
    CloseHandle(writeEnd);
    out.clear();
    if (!started) {
        CloseHandle(readEnd);
        return false;
    }
    char buf[4096];
    DWORD n;
    while (ReadFile(readEnd, buf, sizeof buf, &n, nullptr) && n > 0) out.append(buf, n);
    CloseHandle(readEnd);
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    CloseHandle(info.hThread);
    return code == 0;
}

bool captureOutputQuiet(const std::vector<std::string> &argv) {
    std::string out;
    return captureOutput(argv, out);
}

bool isRoot() { return false; }

bool startGui() {
    wchar_t self[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring path(self, n);
    path = path.substr(0, path.find_last_of(L"\\/") + 1) + L"catberry-gui.exe";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
std::vector<std::string> withSudo(std::vector<std::string> argv) { return argv; }

#else

#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
std::vector<char *> cArgs(const std::vector<std::string> &argv) {
    std::vector<char *> args;
    for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    return args;
}

int waitFor(pid_t pid) {
    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return 127;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
}
} // namespace

int runProgram(const std::vector<std::string> &argv) {
    if (argv.empty()) return 127;
    std::vector<char *> args = cArgs(argv);
    pid_t pid = fork();
    if (pid < 0) return 127;
    if (pid == 0) {
        execvp(args[0], args.data());
        _exit(127);
    }
    return waitFor(pid);
}

bool captureOutput(const std::vector<std::string> &argv, std::string &out) {
    out.clear();
    if (argv.empty()) return false;
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) return false;
    std::vector<char *> args = cArgs(argv);
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return false;
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        close(fds[0]);
        close(fds[1]);
        execvp(args[0], args.data());
        _exit(127);
    }
    close(fds[1]);
    char buf[4096];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR))
        if (n > 0) out.append(buf, size_t(n));
    close(fds[0]);
    return waitFor(pid) == 0;
}

bool captureOutputQuiet(const std::vector<std::string> &argv) {
    std::string out;
    return captureOutput(argv, out);
}

bool isRoot() { return geteuid() == 0; }

std::vector<std::string> withSudo(std::vector<std::string> argv) {
    if (isRoot()) return argv;
    const char *gui = std::getenv("CATBERRY_GUI");
    argv.insert(argv.begin(), gui && std::string(gui) == "1" ? "pkexec" : "sudo");
    return argv;
}

bool startGui() {
    std::string program = "catberry-gui";
    char self[4096];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n > 0) {
        std::string dir(self, size_t(n));
        dir = dir.substr(0, dir.find_last_of('/') + 1);
        if (access((dir + program).c_str(), X_OK) == 0) program = dir + program;
    }
    // Is it there at all? (execvp in the grandchild can't report back.)
    if (program.find('/') == std::string::npos && !captureOutputQuiet({"sh", "-c", "command -v catberry-gui"})) return false;
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        if (fork() != 0) _exit(0);  // the window isn't our child: the terminal can close
        setsid();
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
        execlp(program.c_str(), program.c_str(), (char *)nullptr);
        _exit(127);
    }
    waitFor(pid);
    return true;
}

#endif
