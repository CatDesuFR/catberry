#pragma once
// Starting and stopping Spotify, and small process helpers.
#include "spotify_find.h"

#include <functional>
#include <string>
#include <vector>

// Starts argv[0] with the rest as arguments, detached from us; false if it couldn't start.
bool spawnDetached(const std::vector<std::string> &argv);
// Runs argv and waits; returns the exit code (-1 if it couldn't start). Output goes to `out` when given.
int runAndWait(const std::vector<std::string> &argv, std::string *out = nullptr);
// Runs argv and waits, handing each output line (stdout and stderr) to onLine. Returns the exit code.
int runStreaming(const std::vector<std::string> &argv, const std::function<void(const std::string &)> &onLine);
bool spotifyRunning(const Spotify &s);
// Closes Spotify and waits up to timeoutMs for it to be gone.
bool closeSpotify(const Spotify &s, int timeoutMs);
int currentPid();
bool pidAlive(int pid);
std::string selfExePath();

// An exclusive lock on a file, shared between processes; released by
// release() or when the guard is destroyed (or the process ends).
class LaunchGuard {
  public:
    LaunchGuard() = default;
    LaunchGuard(const LaunchGuard &) = delete;
    LaunchGuard &operator=(const LaunchGuard &) = delete;
    ~LaunchGuard() { release(); }
    // Waits up to timeoutMs for the lock.
    bool acquire(const std::string &path, int timeoutMs);
    void release();

  private:
#ifdef _WIN32
    void *handle_ = nullptr;
#else
    int fd_ = -1;
#endif
};
