#include "process.h"

#include <chrono>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>

namespace {
// As CommandLineToArgvW reads it back.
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
} // namespace

struct Child::Inside {
    HANDLE process = nullptr, job = nullptr, pipe = nullptr;
    ~Inside() { for (HANDLE h : {process, job, pipe}) if (h) CloseHandle(h); }
};

Child::Child(const Start &s) : in_(new Inside) {
    std::wstring line;
    for (auto &a : s.argv) line += (line.empty() ? L"" : L" ") + quoted(path8(a).wstring());
    std::wstring block;
    if (wchar_t *all = GetEnvironmentStringsW()) {
        for (wchar_t *v = all; *v; v += wcslen(v) + 1) {
            std::wstring one = v;
            const std::string name = lower(text(fs::path(one.substr(0, one.find(L'=', 1)))));
            bool keep = true;
            for (auto &p : s.unsetPrefixes) keep = keep && !startsWith(name, lower(p));
            for (auto &p : s.set) keep = keep && name != lower(p.first);
            if (keep) block += one + L'\0';
        }
        FreeEnvironmentStringsW(all);
    }
    for (auto &p : s.set) block += path8(p.first + "=" + p.second).wstring() + L'\0';
    block += L'\0';
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE out = nullptr;
    HANDLE nothing = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
    if (s.pipe) {
        if (!CreatePipe(&in_->pipe, &out, &inherit, 0)) throw Fail("Could not start " + s.argv[0] + ".");
        SetHandleInformation(in_->pipe, HANDLE_FLAG_INHERIT, 0);
    } else if (!s.log.empty()) {
        std::error_code ec;
        fs::create_directories(s.log.parent_path(), ec);
        out = CreateFileW(s.log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &inherit, CREATE_ALWAYS, 0, nullptr);
        if (out == INVALID_HANDLE_VALUE) out = nullptr;
    }
    STARTUPINFOW info{};
    info.cb = sizeof info;
    info.dwFlags = STARTF_USESTDHANDLES;
    info.hStdInput = nothing;
    info.hStdOutput = info.hStdError = out ? out : nothing;
    PROCESS_INFORMATION made{};
    const BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
                                   block.data(), s.in.empty() ? nullptr : s.in.c_str(), &info, &made);
    const DWORD why = GetLastError();
    if (out) CloseHandle(out);
    CloseHandle(nothing);
    if (!ok) throw Fail("Could not start " + s.argv[0] + " (error " + std::to_string(why) + ").");
    in_->job = CreateJobObjectW(nullptr, nullptr);
    AssignProcessToJobObject(in_->job, made.hProcess);
    ResumeThread(made.hThread);
    CloseHandle(made.hThread);
    in_->process = made.hProcess;
}
Child::~Child() = default;
bool Child::running() { return WaitForSingleObject(in_->process, 0) == WAIT_TIMEOUT; }
int Child::exitCode() {
    WaitForSingleObject(in_->process, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(in_->process, &code);
    return int(code);
}
bool Child::read(std::string &more) {
    DWORD there = 0, n = 0;
    char part[4096];
    if (!PeekNamedPipe(in_->pipe, nullptr, 0, nullptr, &there, nullptr) || !there) return false;
    if (!ReadFile(in_->pipe, part, sizeof part, &n, nullptr) || !n) return false;
    more.append(part, n);
    return true;
}
void Child::stop() {
    if (!TerminateJobObject(in_->job, 1)) TerminateProcess(in_->process, 1);
    WaitForSingleObject(in_->process, 5000);
}

bool onPath(const std::string &program) {
    wchar_t found[MAX_PATH];
    return SearchPathW(nullptr, path8(program).c_str(), L".exe", MAX_PATH, found, nullptr) > 0;
}
void openOutside(const fs::path &what) { ShellExecuteW(nullptr, L"open", what.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

std::vector<fs::path> choose(Pick what, const std::string &title, const std::string &kind, const std::vector<std::string> &endings, const std::string &name) {
    std::vector<fs::path> out;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileDialog *d = nullptr;
    if (SUCCEEDED(CoCreateInstance(what == Pick::Save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) {
        DWORD flags = 0;
        d->GetOptions(&flags);
        flags |= FOS_FORCEFILESYSTEM;
        if (what == Pick::Folder) flags |= FOS_PICKFOLDERS;
        if (what == Pick::Files) flags |= FOS_ALLOWMULTISELECT;
        d->SetOptions(flags);
        d->SetTitle(path8(title).c_str());
        std::wstring label = path8(kind).wstring(), pattern;
        for (auto &e : endings) pattern += (pattern.empty() ? L"*." : L";*.") + path8(e).wstring();
        COMDLG_FILTERSPEC spec{label.c_str(), pattern.c_str()};
        if (!endings.empty() && what != Pick::Folder) d->SetFileTypes(1, &spec);
        if (what == Pick::Save) {
            d->SetFileName(path8(name).c_str());
            if (!endings.empty()) d->SetDefaultExtension(path8(endings[0]).c_str());
        }
        auto add = [&](IShellItem *item) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out.emplace_back(p); CoTaskMemFree(p); }
            item->Release();
        };
        if (SUCCEEDED(d->Show(GetActiveWindow()))) {
            IFileOpenDialog *many = nullptr;
            IShellItemArray *items = nullptr;
            IShellItem *one = nullptr;
            if (what == Pick::Files && SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&many))) && SUCCEEDED(many->GetResults(&items))) {
                DWORD n = 0;
                items->GetCount(&n);
                for (DWORD i = 0; i < n; i++) if (SUCCEEDED(items->GetItemAt(i, &one))) add(one);
                items->Release();
            } else if (SUCCEEDED(d->GetResult(&one))) add(one);
            if (many) many->Release();
        }
        d->Release();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return out;
}

#else
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

struct Child::Inside {
    pid_t pid = -1;
    int pipe = -1;
    bool ended = false;
    int code = 1;
    void look(int how) {
        int status = 0;
        if (ended) return;
        pid_t got;
        while ((got = waitpid(pid, &status, how)) < 0 && errno == EINTR) {}
        if (got == 0) return;
        ended = true;
        if (got > 0) code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }
    ~Inside() { if (pipe >= 0) close(pipe); }
};

Child::Child(const Start &s) : in_(new Inside) {
    std::vector<char *> args;
    for (auto &a : s.argv) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    std::vector<std::string> vars;
    for (char **v = environ; *v; v++) {
        std::string one = *v, name = one.substr(0, one.find('='));
        bool keep = !s.set.count(name);
        for (auto &p : s.unsetPrefixes) keep = keep && !startsWith(name, p);
        if (keep) vars.push_back(one);
    }
    for (auto &p : s.set) vars.push_back(p.first + "=" + p.second);
    std::vector<char *> envs;
    for (auto &v : vars) envs.push_back(v.data());
    envs.push_back(nullptr);
    int out[2] = {-1, -1}, tell[2];
    if (pipe2(tell, O_CLOEXEC) != 0) throw Fail("Could not start " + s.argv[0] + ".");
    if (s.pipe && pipe2(out, O_CLOEXEC) != 0) {
        close(tell[0]); close(tell[1]);
        throw Fail("Could not start " + s.argv[0] + ".");
    }
    std::error_code ec;
    if (!s.log.empty()) fs::create_directories(s.log.parent_path(), ec);
    const std::string log = s.log.string(), in = s.in.string();
    in_->pid = fork();
    if (in_->pid == 0) {
        setpgid(0, 0);
        signal(SIGPIPE, SIG_DFL);
        int null = open("/dev/null", O_RDWR);
        dup2(null, 0);
        int to = s.pipe ? out[1] : log.empty() ? null : open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        dup2(to >= 0 ? to : null, 1);
        dup2(1, 2);
        environ = envs.data();
        if (in.empty() || chdir(in.c_str()) == 0) execvp(args[0], args.data());
        int why = errno;
        (void)!write(tell[1], &why, sizeof why);
        _exit(127);
    }
    close(tell[1]);
    if (out[1] >= 0) close(out[1]);
    int why = 0;
    if (in_->pid > 0) {
        setpgid(in_->pid, in_->pid);
        ssize_t n;
        while ((n = ::read(tell[0], &why, sizeof why)) < 0 && errno == EINTR) {}
        if (n <= 0) why = 0;
    } else why = errno;
    close(tell[0]);
    if (out[0] >= 0) { in_->pipe = out[0]; fcntl(out[0], F_SETFL, O_NONBLOCK); }
    if (why) {
        if (in_->pid > 0) in_->look(0);
        throw Fail("Could not start " + s.argv[0] + ": " + std::strerror(why) + ".");
    }
}
Child::~Child() { in_->look(WNOHANG); }
bool Child::running() { in_->look(WNOHANG); return !in_->ended; }
int Child::exitCode() { in_->look(0); return in_->code; }
bool Child::read(std::string &more) {
    char part[4096];
    ssize_t n = ::read(in_->pipe, part, sizeof part);
    if (n <= 0) return false;
    more.append(part, size_t(n));
    return true;
}
void Child::stop() {
    if (!running()) return;
    kill(-in_->pid, SIGTERM);
    for (int i = 0; i < 60 && running(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    kill(-in_->pid, SIGKILL);
    in_->look(0);
}

bool onPath(const std::string &program) {
    for (auto &dir : split(envText("PATH"), ':'))
        if (!dir.empty() && access((dir + "/" + program).c_str(), X_OK) == 0 && !fs::is_directory(dir + "/" + program)) return true;
    return false;
}
void openOutside(const fs::path &what) {
    try { Child child({{"xdg-open", what.string()}, {}, {}, {}, {}, false}); } catch (const Fail &) {}
}

std::vector<fs::path> choose(Pick what, const std::string &title, const std::string &kind, const std::vector<std::string> &endings, const std::string &name) {
    std::string pattern;
    for (auto &e : endings) {
        // Both dialogs tell upper from lower case.
        std::string up = e;
        for (char &c : up) c = char(toupper(c));
        pattern += (pattern.empty() ? "*." : " *.") + e + " *." + up;
    }
    const std::string home = envText("HOME");
    Start s;
    s.pipe = true;
    const bool kde = envText("XDG_CURRENT_DESKTOP").find("KDE") != std::string::npos;
    if (onPath("kdialog") && (kde || !onPath("zenity"))) {
        s.argv = {"kdialog", "--title", title};
        if (what == Pick::Folder) s.argv.insert(s.argv.end(), {"--getexistingdirectory", home});
        else {
            s.argv.insert(s.argv.end(), {what == Pick::Save ? "--getsavefilename" : "--getopenfilename", what == Pick::Save ? home + "/" + name : home});
            s.argv.push_back(pattern.empty() ? "*" : kind + " (" + pattern + ")");
            if (what == Pick::Files) s.argv.insert(s.argv.end(), {"--multiple", "--separate-output"});
        }
    } else if (onPath("zenity")) {
        s.argv = {"zenity", "--file-selection", "--title=" + title, "--separator=\n"};
        if (what == Pick::Folder) s.argv.push_back("--directory");
        if (what == Pick::Files) s.argv.push_back("--multiple");
        if (what == Pick::Save) s.argv.insert(s.argv.end(), {"--save", "--confirm-overwrite", "--filename=" + home + "/" + name});
        if (!pattern.empty() && what != Pick::Folder) s.argv.push_back("--file-filter=" + kind + " | " + pattern);
    } else throw Fail("Choosing files needs kdialog or zenity. Install one of them, or type the path.");
    // What the dialogs complain about on stderr must not be taken for a file.
    s.argv.insert(s.argv.begin(), {"sh", "-c", "exec \"$@\" 2>/dev/null", "sh"});
    std::string out;
    std::vector<fs::path> files;
    if (capture(s, out)) for (auto &line : split(out, '\n')) if (!line.empty()) files.emplace_back(line);
    if (what == Pick::Save && !files.empty() && !endings.empty() && files[0].extension().empty()) files[0] += "." + endings[0];
    return files;
}
#endif

bool capture(const Start &start, std::string &out) {
    Start s = start;
    s.pipe = true;
    Child child(s);
    for (;;) {
        const bool on = child.running();
        bool some = false;
        while (child.read(out)) some = true;
        if (!on) return child.exitCode() == 0;
        if (!some) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void runToEnd(const Start &start, const std::function<void(const std::string &)> &line, const std::function<bool()> &stopped) {
    Start s = start;
    s.pipe = true;
    Child child(s);
    std::string rest, last;
    for (;;) {
        // Wine leaves a server running that holds the pipe: the end of the program counts.
        const bool on = child.running();
        bool some = false;
        while (child.read(rest)) some = true;
        for (size_t at; (at = rest.find_first_of("\r\n")) != std::string::npos; rest.erase(0, at + 1)) {
            std::string one = trim(rest.substr(0, at));
            if (!one.empty()) line(last = one);
        }
        if (stopped()) { child.stop(); throw Fail("Stopped."); }
        if (!on) break;
        if (!some) std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    if (!trim(rest).empty()) line(last = trim(rest));
    if (child.exitCode() != 0) throw Fail(last.empty() ? s.argv[0] + " did not finish." : last);
}
