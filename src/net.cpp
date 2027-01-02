#include "net.h"
#include "process.h"

#include <chrono>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif

void download(const Remote &what, const fs::path &file, const Report &report) {
    std::error_code ec;
    if (fs::is_regular_file(file, ec) && fs::file_size(file, ec) == what.size && sha256File(file, report.stopped) == what.sha256) return;
    fs::create_directories(file.parent_path(), ec);
    fs::path part = file;
    part += "." + what.sha256.substr(0, 8) + ".part";
    // What was begun of another version is of no use any more.
    const std::string begin = text(file.filename()) + ".";
    for (fs::directory_iterator it(file.parent_path(), ec), end; !ec && it != end;) {
        const fs::path other = it->path();
        it.increment(ec);
        std::error_code e;
        if (other != part && startsWith(text(other.filename()), begin) && endsWith(text(other.filename()), ".part")) fs::remove(other, e);
    }
    auto have = [&] { std::error_code e; uint64_t n = fs::file_size(part, e); return e ? 0 : n; };
    if (have() > what.size) fs::remove(part, ec);
    if (freeSpace(file.parent_path()) < what.size - have() + (50u << 20))
        throw Fail("There is not enough free space for " + sizeText(what.size) + " in " + text(file.parent_path()) + ".");
    // Files from a server on this PC are for the tests only.
    const bool test = !envText("OLIVE_TEST_URL").empty();
    const std::string url = test ? envText("OLIVE_TEST_URL") + "/" + what.url.substr(what.url.rfind('/') + 1) : what.url;
    if (have() < what.size) {
        Start s;
#ifdef _WIN32
        // The one that comes with Windows, and no other that happens to lie around.
        wchar_t system[MAX_PATH] = {};
        GetSystemDirectoryW(system, MAX_PATH);
        s.argv = {text(fs::path(system) / "curl.exe")};
#else
        s.argv = {"curl"};
#endif
        s.argv.insert(s.argv.end(), {"-q", "-fsSL", "--retry", test ? "0" : "3", "--connect-timeout", "20", "--speed-time", "60", "--speed-limit", "200",
                                     "--proto", test ? "=http" : "=https", "--proto-redir", test ? "=http" : "=https",
                                     "--max-filesize", std::to_string(what.size), "-C", "-", "-o", text(part.filename()), "--", url});
        s.in = file.parent_path();
        s.pipe = true;
        Child child(s);
        std::string said;
        while (child.running()) {
            report.progress(have(), what.size);
            if (report.stopped()) { child.stop(); throw Fail("Stopped. What was downloaded is kept and continued next time."); }
            while (child.read(said)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
        while (child.read(said)) {}
        if (child.exitCode() != 0) {
            if (child.exitCode() == 33 || child.exitCode() == 36) fs::remove(part, ec);  // the server cannot continue it
            said = trim(said);
            throw Fail("The download stopped: " + (said.empty() ? "curl ended with " + std::to_string(child.exitCode()) : said.substr(said.rfind('\n') + 1)) +
                       ". Try again; it continues where it was.");
        }
    }
    report.progress(what.size, what.size);
    report.say("Checking " + text(file.filename()));
    const std::string sum = sha256File(part, report.stopped);
    if (report.stopped()) throw Fail("Stopped.");
    if (have() != what.size || sum != what.sha256) {
        fs::remove(part, ec);
        throw Fail("The downloaded " + text(file.filename()) + " is not the right file, so it was thrown away. Try again later.");
    }
    replaceFile(part, file);
}
