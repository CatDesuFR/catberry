#include "dialogs.h"

#include "proc.h"

#include <cstdio>
#include <sstream>
#include <stdexcept>

namespace {
const char *kAudioExts[] = {"mp3", "m4a", "flac", "wav", "ogg", "opus", "aac"};
const char *kCoverExts[] = {"png", "jpg", "jpeg", "webp", "gif", "mp4"};
} // namespace

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>

std::vector<std::string> pickFiles(const std::string &kind) {
    bool audio = kind == "audio";
    std::vector<std::string> out;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog *dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
        CoUninitialize();
        throw std::runtime_error("Couldn't open a file picker");
    }
    std::wstring spec;
    for (const char *e : audio ? std::vector<const char *>(std::begin(kAudioExts), std::end(kAudioExts))
                               : std::vector<const char *>(std::begin(kCoverExts), std::end(kCoverExts))) {
        if (!spec.empty()) spec += L";";
        spec += L"*.";
        for (const char *c = e; *c; ++c) spec += static_cast<wchar_t>(*c);
    }
    COMDLG_FILTERSPEC filter{audio ? L"Audio files" : L"Images and MP4 videos", spec.c_str()};
    dlg->SetFileTypes(1, &filter);
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (audio ? static_cast<DWORD>(FOS_ALLOWMULTISELECT) : 0u));
    dlg->SetTitle(audio ? L"Import songs" : L"Choose a cover");
    if (SUCCEEDED(dlg->Show(GetForegroundWindow()))) {
        IShellItemArray *items = nullptr;
        if (SUCCEEDED(dlg->GetResults(&items))) {
            DWORD n = 0;
            items->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem *item = nullptr;
                PWSTR path = nullptr;
                if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    int len = WideCharToMultiByte(CP_UTF8, 0, path, -1, nullptr, 0, nullptr, nullptr);
                    std::string s(static_cast<size_t>(len > 0 ? len - 1 : 0), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, path, -1, s.data(), len, nullptr, nullptr);
                    out.push_back(s);
                    CoTaskMemFree(path);
                }
                if (item) item->Release();
            }
            items->Release();
        }
    }
    dlg->Release();
    CoUninitialize();
    return out;
}
namespace {
std::wstring wide(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
} // namespace

void showMessage(const std::string &title, const std::string &text) {
    MessageBoxW(nullptr, wide(text).c_str(), wide(title).c_str(), MB_OK | MB_ICONWARNING);
}
#else
#include "media.h"
#include "paths.h"

std::vector<std::string> pickFiles(const std::string &kind) {
    bool audio = kind == "audio";
    std::string patterns;
    for (const char *e : audio ? std::vector<const char *>(std::begin(kAudioExts), std::end(kAudioExts))
                               : std::vector<const char *>(std::begin(kCoverExts), std::end(kCoverExts)))
        patterns += std::string(patterns.empty() ? "" : " ") + "*." + e;
    std::string title = audio ? "Import songs" : "Choose a cover";
    Paths p = defaultPaths();
    std::vector<std::string> argv;
    if (auto z = findTool("zenity", p)) {
        argv = {*z, "--file-selection", "--title=" + title, "--separator=\n",
                "--file-filter=" + std::string(audio ? "Audio files" : "Images and MP4 videos") + " | " + patterns};
        if (audio) argv.push_back("--multiple");
    } else if (auto k = findTool("kdialog", p)) {
        argv = {*k, "--title", title, "--getopenfilename", homeDir(), patterns};
        if (audio) {
            argv.push_back("--multiple");
            argv.push_back("--separate-output");
        }
    } else {
        throw std::runtime_error("Install zenity or kdialog so spotifyao can show a file picker.");
    }
    std::string out;
    if (runAndWait(argv, &out) != 0) return {};
    std::vector<std::string> paths;
    std::istringstream in(out);
    for (std::string line; std::getline(in, line);)
        if (!line.empty() && line[0] == '/') paths.push_back(line);
    return paths;
}

void showMessage(const std::string &title, const std::string &text) {
    std::fprintf(stderr, "%s: %s\n", title.c_str(), text.c_str());
    Paths p = defaultPaths();
    std::string sink;
    if (auto z = findTool("zenity", p)) runAndWait({*z, "--warning", "--title=" + title, "--text=" + text}, &sink);
    else if (auto k = findTool("kdialog", p)) runAndWait({*k, "--title", title, "--sorry", text}, &sink);
}
#endif
