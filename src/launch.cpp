#include "launch.h"

#include "process.h"
#include "assets.h"
#include "sky.h"
#include "preset.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
const char *kApp = "org.vinegarhq.Sober";
} // namespace

// Starts a program that outlives Chablis. False if it couldn't actually be run.
bool startDetached(const std::vector<std::string> &argv) {
    std::vector<char *> args;
    for (auto &a : argv) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    // A pipe whose write end closes on a successful exec: EOF means the program
    // started, bytes mean execvp failed and reported its errno.
    int efd[2];
    if (pipe(efd) != 0) return false;
    fcntl(efd[1], F_SETFD, FD_CLOEXEC);
    pid_t pid = fork();
    if (pid < 0) { close(efd[0]); close(efd[1]); return false; }
    if (pid == 0) {
        close(efd[0]);
        setsid();
        if (fork() != 0) _exit(0);
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
        execvp(args[0], args.data());
        int err = errno;
        while (write(efd[1], &err, sizeof err) < 0 && errno == EINTR) {}
        _exit(127);
    }
    close(efd[1]);
    int status = 0;
    if (waitpid(pid, &status, 0) != pid || status != 0) { close(efd[0]); return false; }
    int err = 0;
    ssize_t n;
    while ((n = read(efd[0], &err, sizeof err)) < 0 && errno == EINTR) {}
    close(efd[0]);
    return n == 0;
}

bool soberInstalled() { return captureOutputQuiet({"sh", "-c", "flatpak info org.vinegarhq.Sober 2>/dev/null"}); }

bool soberRunning(bool *known) {
    std::string out;
    bool ok = captureOutput({"sh", "-c", "flatpak ps --columns=application 2>/dev/null"}, out);
    if (known) *known = ok;
    return out.find(kApp) != std::string::npos;
}

OverlayLock::OverlayLock(const Paths &paths, std::string &error) {
    std::error_code ec;
    fs::create_directories(paths.data, ec);
    fd_ = open(paths.data.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (fd_ >= 0 && flock(fd_, LOCK_EX | LOCK_NB) == 0) return;
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    error = "Couldn't lock the Chablis data folder. Check that it is accessible and retry after any other Chablis action finishes.";
}

OverlayLock::~OverlayLock() {
    if (fd_ >= 0) close(fd_);
}

bool applySettings(const Paths &paths, const Settings &s, std::vector<std::string> &notes, std::string &error) {
    std::error_code ec;
    std::string msg;
    if (!fs::exists(paths.soberConfig, ec)) {
        notes.push_back("Sober hasn't been opened yet. Once Roblox has started, close it and launch again to get your settings.");
        return true;
    }
    if (!setFlags(paths, s.flags, error) || !setCloseOnLeave(paths, s.closeOnLeave, error)) return false;
    if (!setFpsCap(paths, s.fps, msg)) notes.push_back(msg);
    if (skyOutdated(paths, s.sky) && applySky(paths, s.sky, msg) != SkyResult::Applied) notes.push_back(msg);
    return true;
}

LaunchResult launch(const Paths &paths, const Settings &s, std::string &message, const UniversalPreset *build,
                    const std::string &joinUri) {
    message.clear();
    if (!soberInstalled()) {
        message = "Sober isn't installed. Chablis uses it to run Roblox on Linux. Install it with: flatpak install flathub org.vinegarhq.Sober";
        return LaunchResult::NoSober;
    }
    OverlayLock lock(paths, message);
    if (!lock) return LaunchResult::Failed;
    bool known = false, running = soberRunning(&known);
    if (!known) {
        message = "Couldn't check whether Roblox is open, so nothing was changed.";
        return LaunchResult::Failed;
    }
    if (running) {
        message = "Roblox is already open. Close it first, so your settings can take effect.";
        return LaunchResult::AlreadyRunning;
    }
    std::vector<std::string> notes;
    Settings selected = s;
    std::error_code ec;
    if (build && !fs::is_regular_file(paths.soberConfig, ec)) {
        message = "Start Sober once so it can set up Roblox, then close it and launch this build.";
        return LaunchResult::Failed;
    }
    if (build && !build->applyBuild(paths, selected.sky, message)) return LaunchResult::Failed;
    if (!applySettings(paths, selected, notes, message)) return LaunchResult::Failed;
    std::vector<std::string> argv = {"flatpak", "run", kApp};
    if (!joinUri.empty()) argv.push_back(joinUri);
    if (!startDetached(argv)) {
        message = "Couldn't start Sober.";
        return LaunchResult::Failed;
    }
    for (auto &n : notes) message += (message.empty() ? "" : "\n") + n;
    return LaunchResult::Started;
}

bool blockedWhileRunning(std::string &message) {
    bool known = false, running = soberRunning(&known);
    if (!known) {
        message = "Couldn't check whether Roblox is open, so nothing was changed.";
        return true;
    }
    if (running) {
        message = "Roblox is open. Close it first, so Chablis can change its files safely.";
        return true;
    }
    return false;
}

namespace {
constexpr const char *kSkyRestoreFailed = "Couldn't restore the sky. Try the restore again.";

bool restoreOverlay(const Paths &paths, std::string &message) {
    bool skyOk = removeSky(paths);
    bool texturesOk = removeAllAssets(paths, message);
    if (!skyOk) {
        if (!message.empty()) message += "\n";
        message += kSkyRestoreFailed;
    }
    return skyOk && texturesOk;
}
} // namespace

bool restoreSky(const Paths &paths, std::string &message, bool *skyCleared) {
    message.clear();
    if (skyCleared) *skyCleared = false;
    OverlayLock lock(paths, message);
    if (!lock || blockedWhileRunning(message) || !clearSavedSky(paths, message)) return false;
    if (skyCleared) *skyCleared = true;
    if (!removeSky(paths)) {
        message = kSkyRestoreFailed;
        return false;
    }
    message = "Restored the original sky.";
    return true;
}

bool restoreAllAssets(const Paths &paths, std::string &message, bool *skyCleared) {
    message.clear();
    if (skyCleared) *skyCleared = false;
    OverlayLock lock(paths, message);
    if (!lock || blockedWhileRunning(message) || !clearSavedSky(paths, message)) return false;
    if (skyCleared) *skyCleared = true;
    if (!restoreOverlay(paths, message)) return false;
    message = "Restored the original sky and textures.";
    return true;
}

bool undoAll(const Paths &paths, std::string &message) {
    message.clear();
    OverlayLock lock(paths, message);
    if (!lock || blockedWhileRunning(message)) return false;
    bool assetsOk = restoreOverlay(paths, message);
    // Only Chablis's own changes are undone; anything else set in Sober since then stays.
    Paths old = paths;
    old.soberConfig = paths.backups() / paths.soberConfig.filename();
    old.basicSettings = paths.backups() / paths.basicSettings.filename();
    std::error_code ec;
    std::string error;
    bool settingsOk = true;
    if (fs::exists(old.soberConfig, ec)) {
        Flags flags;
        settingsOk = readFlags(old, flags, error) && setFlags(paths, flags, error);
        // The switch may not have been there at all.
        bool had = readCloseOnLeave(old, true) == readCloseOnLeave(old, false);
        settingsOk = settingsOk && (had ? setCloseOnLeave(paths, readCloseOnLeave(old, true), error) : unsetCloseOnLeave(paths, error));
    }
    settingsOk = restoreFpsCap(paths, old.basicSettings, error) && settingsOk;
    bool ok = assetsOk && settingsOk;
    if (ok)
        message = "Sober's flags, frame rate cap, sky and textures are back to how they were before Chablis.";
    else if (!settingsOk && !error.empty()) {
        if (!message.empty()) message += "\n";
        message += error;
    }
    return ok;
}

bool replaceAssetSafely(const Paths &paths, const std::string &apkPath, const fs::path &source, std::string &error) {
    OverlayLock lock(paths, error);
    if (!lock || blockedWhileRunning(error)) return false;
    return replaceAsset(paths, apkPath, source, error);
}

bool removeReplacementSafely(const Paths &paths, const std::string &apkPath, std::string &error) {
    OverlayLock lock(paths, error);
    if (!lock || blockedWhileRunning(error)) return false;
    return removeReplacement(paths, apkPath, error);
}
