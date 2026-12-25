#include "launch.h"

#include "process.h"
#include "assets.h"
#include "sky.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
const char *kApp = "org.vinegarhq.Sober";

// Starts a program that outlives Chablis.
bool startDetached(const std::vector<std::string> &argv) {
    std::vector<char *> args;
    for (auto &a : argv) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        setsid();
        if (fork() != 0) _exit(0);
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
        execvp(args[0], args.data());
        _exit(127);
    }
    int status = 0;
    return waitpid(pid, &status, 0) == pid && status == 0;
}
} // namespace

bool soberInstalled() { return captureOutputQuiet({"sh", "-c", "flatpak info org.vinegarhq.Sober 2>/dev/null"}); }

bool soberRunning(bool *known) {
    std::string out;
    bool ok = captureOutput({"sh", "-c", "flatpak ps --columns=application 2>/dev/null"}, out);
    if (known) *known = ok;
    return out.find(kApp) != std::string::npos;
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

LaunchResult launch(const Paths &paths, const Settings &s, std::string &message) {
    message.clear();
    if (!soberInstalled()) {
        message = "Sober isn't installed. Chablis uses it to run Roblox on Linux. Install it with: flatpak install flathub org.vinegarhq.Sober";
        return LaunchResult::NoSober;
    }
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
    if (!applySettings(paths, s, notes, message)) return LaunchResult::Failed;
    if (!startDetached({"flatpak", "run", kApp})) {
        message = "Couldn't start Sober.";
        return LaunchResult::Failed;
    }
    for (auto &n : notes) message += (message.empty() ? "" : "\n") + n;
    return LaunchResult::Started;
}

bool undoAll(const Paths &paths, std::string &message) {
    message.clear();
    bool known = false, running = soberRunning(&known);
    if (running || !known) {
        message = known ? "Roblox is open. Close it first." : "Couldn't check whether Roblox is open, so nothing was changed.";
        return false;
    }
    removeSky(paths);
    removeAllAssets(paths);
    // Only Chablis's own changes are undone; anything else set in Sober since then stays.
    Paths old = paths;
    old.soberConfig = paths.backups() / paths.soberConfig.filename();
    old.basicSettings = paths.backups() / paths.basicSettings.filename();
    std::error_code ec;
    std::string error;
    bool ok = true;
    if (fs::exists(old.soberConfig, ec)) {
        Flags flags;
        ok = readFlags(old, flags, error) && setFlags(paths, flags, error);
        // The switch may not have been there at all.
        bool had = readCloseOnLeave(old, true) == readCloseOnLeave(old, false);
        ok = ok && (had ? setCloseOnLeave(paths, readCloseOnLeave(old, true), error) : unsetCloseOnLeave(paths, error));
    }
    ok = restoreFpsCap(paths, old.basicSettings, error) && ok;
    message = ok ? "Sober's flags, frame rate cap, sky and textures are back to how they were before Chablis." : error;
    return ok;
}
