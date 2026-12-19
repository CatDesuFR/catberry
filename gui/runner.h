// Runs one command at a time for the window: its output (stdout and stderr)
// is collected as it arrives, answers can be written to its input, and it can
// be stopped. Also starts programs that should keep running on their own.
#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Runner {
public:
    Runner() = default;
    ~Runner();
    Runner(const Runner &) = delete;
    Runner &operator=(const Runner &) = delete;

    // False if one is already running or it couldn't be started.
    bool start(const std::vector<std::string> &argv);
    // True until the command itself has ended (not what it left running).
    bool running() const { return running_; }
    std::string output() const;
    int exitCode() const { return exitCode_; }
    void write(const std::string &text);
    // Ends the command and what it started. A question it is waiting on is
    // answered No first (a package manager running as root can't be killed
    // from here, but it stops at No), then its input is closed.
    void stop();

private:
    void readLoop();
    void closeInput();
    mutable std::mutex mutex_;  // output_ and the handles below
    std::string output_;
    std::thread reader_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<int> exitCode_{0};
#ifdef _WIN32
    void *process_ = nullptr, *in_ = nullptr, *out_ = nullptr, *job_ = nullptr;
#else
    int pid_ = -1, in_ = -1, out_ = -1;
#endif
};

// Runs a program to the end (hidden, no console window) and returns its
// output; true when it exited with 0. Stopped by cancelCaptures().
bool capture(const std::vector<std::string> &argv, std::string &out);
// Stops every capture() in progress, now and later (the window is closing).
void cancelCaptures();

// Starts a program and leaves it running (a tool's own window, a URL opener).
bool startDetached(const std::vector<std::string> &argv);
// Opens a web page or file in the default app.
void openUrl(const std::string &url);
