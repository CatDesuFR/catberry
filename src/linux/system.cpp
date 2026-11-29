// Paths and timing on Linux.

#include "../common/platform.h"
#include "linux.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <system_error>
#include <thread>

fs::path configDir() {
    const char *xdg = std::getenv("XDG_CONFIG_HOME");
    const char *home = std::getenv("HOME");
    fs::path dir = (xdg && *xdg) ? fs::path(xdg) : fs::path(home ? home : ".") / ".config";
    dir /= "catberry";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

fs::path runtimeDir() {
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    fs::path dir = (runtime && *runtime) ? fs::path(runtime) / "catberry"
                                         : fs::path("/tmp") / ("catberry-" + std::to_string(getuid()));
    mkdir(dir.c_str(), 0700);
    return dir;
}

// Sleep until an absolute steady-clock deadline. clock_nanosleep with
// TIMER_ABSTIME has no relative-sleep drift and, with low timer slack, wakes
// within a few tens of microseconds. steady_clock is CLOCK_MONOTONIC on Linux,
// so its epoch and clock_nanosleep's match.
static void sleepAbs(Clock::time_point deadline) {
    auto ns = std::chrono::time_point_cast<std::chrono::nanoseconds>(deadline).time_since_epoch().count();
    timespec ts{static_cast<time_t>(ns / 1000000000), static_cast<long>(ns % 1000000000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {
    }
}

void sleepUntil(Clock::time_point deadline, const std::function<bool()> &cancelled) {
    // Ask the kernel to round our wakeups up by as little as possible.
    thread_local bool slackSet = [] { prctl(PR_SET_TIMERSLACK, 1UL); return true; }();
    (void)slackSet;
    // The last stretch is spun so an event lands on its deadline, not a
    // scheduler tick later; the kernel sleep covers everything before it.
    constexpr auto kSpin = std::chrono::microseconds(250);
    while (!cancelled()) {
        auto now = Clock::now();
        if (now >= deadline) return;
        if (deadline - now <= kSpin) {
            while (Clock::now() < deadline)
                if (cancelled()) return;
            return;
        }
        // Absolute sleep, but in short slices so a cancel is noticed quickly.
        // Stop a spin-window short of the deadline and finish by spinning.
        sleepAbs(std::min(deadline - kSpin, now + std::chrono::milliseconds(10)));
    }
}

long currentPid() { return getpid(); }
