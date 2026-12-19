#include "runner.h"

#include <chrono>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

Runner::~Runner() {
    stop();
    if (reader_.joinable()) reader_.join();
}

bool capture(const std::vector<std::string> &argv, std::string &out) {
    Runner r;
    if (!r.start(argv)) {
        out = r.output();
        return false;
    }
    while (r.running()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    out = r.output();
    return r.exitCode() == 0;
}

std::string Runner::output() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return output_;
}

#ifdef _WIN32

namespace {
std::wstring widen(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// One argument, quoted the way CommandLineToArgvW reads it back.
std::wstring quote(const std::wstring &arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') { backslashes++; continue; }
        if (c == L'"') out.append(backslashes * 2 + 1, L'\\');
        else out.append(backslashes, L'\\');
        backslashes = 0;
        out += c;
    }
    out.append(backslashes * 2, L'\\');
    return out + L"\"";
}

std::wstring commandLine(const std::vector<std::string> &argv) {
    std::wstring line;
    for (const auto &a : argv) {
        if (!line.empty()) line += L' ';
        line += quote(widen(a));
    }
    return line;
}
} // namespace

bool Runner::start(const std::vector<std::string> &argv) {
    if (running_ || argv.empty()) return false;
    if (reader_.joinable()) reader_.join();
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE outRead, outWrite, inRead, inWrite;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0)) return false;
    if (!CreatePipe(&inRead, &inWrite, &sa, 0)) {
        CloseHandle(outRead);
        CloseHandle(outWrite);
        return false;
    }
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = outWrite;
    si.hStdError = outWrite;
    si.hStdInput = inRead;
    PROCESS_INFORMATION pi{};
    std::wstring line = commandLine(argv);
    SetEnvironmentVariableW(L"CATBERRY_GUI", L"1");
    // A job that ends with this window: closing it also stops what the command started.
    static HANDLE job = [] {
        HANDLE j = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (j) SetInformationJobObject(j, JobObjectExtendedLimitInformation, &info, sizeof info);
        return j;
    }();
    BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                             nullptr, &si, &pi);
    if (ok) {
        if (job) AssignProcessToJobObject(job, pi.hProcess);
        ResumeThread(pi.hThread);
    }
    CloseHandle(outWrite);
    CloseHandle(inRead);
    if (!ok) {
        CloseHandle(outRead);
        CloseHandle(inWrite);
        std::lock_guard<std::mutex> lock(mutex_);
        output_ = "Couldn't start " + argv[0] + "\n";
        exitCode_ = 1;
        return false;
    }
    CloseHandle(pi.hThread);
    process_ = pi.hProcess;
    in_ = inWrite;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        output_.clear();
    }
    exitCode_ = 0;
    running_ = true;
    reader_ = std::thread([this, outRead] {
        char buf[4096];
        DWORD n;
        while (ReadFile(outRead, buf, sizeof buf, &n, nullptr) && n > 0) {
            std::lock_guard<std::mutex> lock(mutex_);
            for (DWORD k = 0; k < n; k++)
                if (buf[k] != '\r') output_ += buf[k];
        }
        CloseHandle(outRead);
        finish();
    });
    return true;
}

void Runner::finish() {
    WaitForSingleObject(process_, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process_, &code);
    exitCode_ = int(code);
    CloseHandle(process_);
    process_ = nullptr;
    if (in_) CloseHandle(in_);
    in_ = nullptr;
    running_ = false;
}

void Runner::write(const std::string &text) {
    DWORD n;
    if (running_ && in_) WriteFile(in_, text.data(), DWORD(text.size()), &n, nullptr);
}

void Runner::stop() {
    if (running_ && process_) TerminateProcess(process_, 1);
}

bool startDetached(const std::vector<std::string> &argv) {
    if (argv.empty()) return false;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring line = commandLine(argv);
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr,
                        nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

void openUrl(const std::string &url) {
    ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

#else

bool Runner::start(const std::vector<std::string> &argv) {
    if (running_ || argv.empty()) return false;
    if (reader_.joinable()) reader_.join();
    int out[2], in[2];
    if (pipe(out) != 0) return false;
    if (pipe(in) != 0) {
        close(out[0]);
        close(out[1]);
        return false;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(out[0]); close(out[1]); close(in[0]); close(in[1]);
        return false;
    }
    if (pid == 0) {
        setpgid(0, 0);  // its own group, so stop() reaches what it started (sudo, pkexec, the package manager)
        dup2(in[0], 0);
        dup2(out[1], 1);
        dup2(out[1], 2);
        close(out[0]); close(out[1]); close(in[0]); close(in[1]);
        setenv("CATBERRY_GUI", "1", 1);
        std::vector<char *> args;
        for (const auto &a : argv) args.push_back(const_cast<char *>(a.c_str()));
        args.push_back(nullptr);
        execvp(args[0], args.data());
        dprintf(1, "Couldn't start %s\n", args[0]);
        _exit(127);
    }
    setpgid(pid, pid);  // also here: stop() may come before the child got to it
    close(out[1]);
    close(in[0]);
    fcntl(in[1], F_SETFD, FD_CLOEXEC);
    fcntl(out[0], F_SETFD, FD_CLOEXEC);
    pid_ = pid;
    in_ = in[1];
    {
        std::lock_guard<std::mutex> lock(mutex_);
        output_.clear();
    }
    exitCode_ = 0;
    running_ = true;
    int fd = out[0];
    reader_ = std::thread([this, fd] {
        char buf[4096];
        ssize_t n;
        while ((n = read(fd, buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) {
            if (n <= 0) continue;
            std::lock_guard<std::mutex> lock(mutex_);
            output_.append(buf, size_t(n));
        }
        close(fd);
        finish();
    });
    return true;
}

void Runner::finish() {
    int status = 0;
    while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
    exitCode_ = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    pid_ = -1;
    if (in_ >= 0) close(in_);
    in_ = -1;
    running_ = false;
}

void Runner::write(const std::string &text) {
    if (running_ && in_ >= 0) {
        ssize_t n = ::write(in_, text.data(), text.size());
        (void)n;
    }
}

void Runner::stop() {
    if (running_ && pid_ > 0) kill(-pid_, SIGTERM);
}

bool startDetached(const std::vector<std::string> &argv) {
    if (argv.empty()) return false;
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        // Double fork: the program isn't our child, so it never becomes a zombie.
        if (fork() != 0) _exit(0);
        setsid();
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
        std::vector<char *> args;
        for (const auto &a : argv) args.push_back(const_cast<char *>(a.c_str()));
        args.push_back(nullptr);
        execvp(args[0], args.data());
        _exit(127);
    }
    int status;
    waitpid(pid, &status, 0);
    return true;
}

void openUrl(const std::string &url) { startDetached({"xdg-open", url}); }

#endif
