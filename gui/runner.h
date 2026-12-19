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
    bool running() const { return running_; }
    std::string output() const;
    int exitCode() const { return exitCode_; }
    void write(const std::string &text);
    void stop();

private:
    void finish();
    mutable std::mutex mutex_;
    std::string output_;
    std::thread reader_;
    std::atomic<bool> running_{false};
    std::atomic<int> exitCode_{0};
#ifdef _WIN32
    void *process_ = nullptr, *in_ = nullptr;
#else
    int pid_ = -1, in_ = -1;
#endif
};

// Runs a program to the end (hidden, no console window) and returns its
// output; true when it exited with 0.
bool capture(const std::vector<std::string> &argv, std::string &out);

// Starts a program and leaves it running (a tool's own window, a URL opener).
bool startDetached(const std::vector<std::string> &argv);
// Opens a web page or file in the default app.
void openUrl(const std::string &url);
