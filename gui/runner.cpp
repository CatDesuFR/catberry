#include "runner.h"

#include "logic.h"

#include <chrono>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {
std::atomic<bool> g_cancelCaptures{false};
}

void cancelCaptures() { g_cancelCaptures = true; }

bool capture(const std::vector<std::string> &argv, std::string &out) {
    Runner r;
    if (g_cancelCaptures || !r.start(argv)) {
        out = r.output();
        return false;
    }
    while (r.running()) {
        if (g_cancelCaptures) r.stop();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    out = r.output();
    return r.exitCode() == 0 && !g_cancelCaptures;
}

Runner::~Runner() {
    stop();
    if (reader_.joinable()) reader_.join();
}

std::string Runner::output() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return output_;
}

void Runner::stop() {
    if (!running_) return;
    stopping_ = true;
    if (detectPrompt(output()) != Prompt::None) write("n\n");
    closeInput();
    std::lock_guard<std::mutex> lock(mutex_);
#ifdef _WIN32
    if (job_) TerminateJobObject(job_, 1);
    else if (process_) TerminateProcess(process_, 1);
#else
    if (pid_ > 0) kill(-pid_, SIGTERM);
#endif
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
    // Its own job: Stop (and closing the window) ends what it started too.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof info);
    }
    BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                             nullptr, &si, &pi);
    CloseHandle(outWrite);
    CloseHandle(inRead);
    if (!ok) {
        CloseHandle(outRead);
        CloseHandle(inWrite);
        if (job) CloseHandle(job);
        std::lock_guard<std::mutex> lock(mutex_);
        output_ = "Couldn't start " + argv[0] + "\n";
        exitCode_ = 1;
        return false;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        output_.clear();
        process_ = pi.hProcess;
        in_ = inWrite;
        out_ = outRead;
        job_ = job;
    }
    exitCode_ = 0;
    stopping_ = false;
    running_ = true;
    reader_ = std::thread([this] { readLoop(); });
    return true;
}

void Runner::readLoop() {
    char buf[4096];
    bool exited = false;
    while (true) {
        DWORD avail = 0;
        bool pipeOpen = PeekNamedPipe(out_, nullptr, 0, nullptr, &avail, nullptr);
        if (avail > 0) {
            DWORD n = 0;
            if (ReadFile(out_, buf, avail < sizeof buf ? avail : DWORD(sizeof buf), &n, nullptr) && n > 0) {
                std::lock_guard<std::mutex> lock(mutex_);
                for (DWORD k = 0; k < n; k++)
                    if (buf[k] != '\r') output_ += buf[k];
            }
            continue;
        }
        // Done when the pipe is closed, or the command has ended and nothing
        // more is waiting (what it left running may hold the pipe for hours).
        if (!pipeOpen || exited) break;
        exited = WaitForSingleObject(process_, 50) == WAIT_OBJECT_0;
    }
    WaitForSingleObject(process_, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process_, &code);
    exitCode_ = int(code);
    closeInput();
    std::lock_guard<std::mutex> lock(mutex_);
    CloseHandle(process_);
    CloseHandle(out_);
    if (job_) CloseHandle(job_);  // ends what it left running in the job
    process_ = out_ = job_ = nullptr;
    running_ = false;
}

void Runner::closeInput() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (in_) CloseHandle(in_);
    in_ = nullptr;
}

void Runner::write(const std::string &text) {
    std::lock_guard<std::mutex> lock(mutex_);
    DWORD n;
    if (in_) WriteFile(in_, text.data(), DWORD(text.size()), &n, nullptr);
}

bool startDetached(const std::vector<std::string> &argv) {
    if (argv.empty()) return false;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring line = commandLine(argv);
    // Away from any job, so it outlives the window.
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | DETACHED_PROCESS | CREATE_BREAKAWAY_FROM_JOB, nullptr, nullptr, &si, &pi) &&
        !CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr,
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

namespace {
// Everything exec needs, made before fork: after it, in a program with other
// threads, only async-signal-safe calls are allowed.
struct Args {
    std::vector<std::string> strings;
    std::vector<char *> ptrs;
    explicit Args(const std::vector<std::string> &argv) : strings(argv) {
        for (auto &s : strings) ptrs.push_back(s.data());
        ptrs.push_back(nullptr);
    }
};

[[noreturn]] void childFailed(const char *program) {
    const char *msg = "Couldn't start ";
    ssize_t r = ::write(1, msg, strlen(msg));
    r = ::write(1, program, strlen(program));
    r = ::write(1, "\n", 1);
    (void)r;
    _exit(127);
}
} // namespace

bool Runner::start(const std::vector<std::string> &argv) {
    if (running_ || argv.empty()) return false;
    if (reader_.joinable()) reader_.join();
    Args args(argv);
    int out[2], in[2];
    if (pipe2(out, O_CLOEXEC) != 0) return false;
    if (pipe2(in, O_CLOEXEC) != 0) {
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
        signal(SIGPIPE, SIG_DFL);
        dup2(in[0], 0);  // dup2 clears close-on-exec on 0, 1, 2
        dup2(out[1], 1);
        dup2(out[1], 2);
        execvp(args.ptrs[0], args.ptrs.data());
        childFailed(args.ptrs[0]);
    }
    setpgid(pid, pid);  // also here: stop() may come before the child got to it
    close(out[1]);
    close(in[0]);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        output_.clear();
        pid_ = pid;
        in_ = in[1];
        out_ = out[0];
    }
    exitCode_ = 0;
    stopping_ = false;
    running_ = true;
    reader_ = std::thread([this] { readLoop(); });
    return true;
}

void Runner::readLoop() {
    char buf[4096];
    int status = 0;
    bool exited = false;
    while (true) {
        pollfd p{out_, POLLIN, 0};
        int ready = poll(&p, 1, 50);
        if (ready > 0) {
            ssize_t n = read(out_, buf, sizeof buf);
            if (n > 0) {
                std::lock_guard<std::mutex> lock(mutex_);
                output_.append(buf, size_t(n));
                continue;
            }
            if (n == 0 || errno != EINTR) break;  // closed
            continue;
        }
        // Done once the command has ended and nothing more is waiting: what
        // it left running (a restarted Vesktop) may hold the pipe for hours.
        if (exited) break;
        exited = waitpid(pid_, &status, WNOHANG) == pid_;
    }
    if (!exited)
        while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
    exitCode_ = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    closeInput();
    std::lock_guard<std::mutex> lock(mutex_);
    close(out_);
    out_ = -1;
    pid_ = -1;
    running_ = false;
}

void Runner::closeInput() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (in_ >= 0) close(in_);
    in_ = -1;
}

void Runner::write(const std::string &text) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (in_ >= 0) {
        ssize_t n = ::write(in_, text.data(), text.size());
        (void)n;
    }
}

bool startDetached(const std::vector<std::string> &argv) {
    if (argv.empty()) return false;
    Args args(argv);
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        // Double fork: the program isn't our child, so it never becomes a zombie.
        if (fork() != 0) _exit(0);
        setsid();
        signal(SIGPIPE, SIG_DFL);
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
        execvp(args.ptrs[0], args.ptrs.data());
        _exit(127);
    }
    int status;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return true;
}

void openUrl(const std::string &url) { startDetached({"xdg-open", url}); }

#endif
