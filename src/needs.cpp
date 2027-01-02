#include "needs.h"

#include "process.h"

#ifdef _WIN32
uint64_t Needs::downloads() const { return 0; }
Needs readNeeds(const std::string &) { return {}; }
Needs checkNeeds(const Paths &) {
    Needs n;
    n.umu = n.prefix = true, n.proton = "-";
    return n;
}
std::string installNeeds(const Paths &, const Needs &, const Report &) { return ""; }
#else

static const Remote kUmu = {"https://github.com/Open-Wine-Components/umu-launcher/releases/download/1.4.4/umu-launcher-1.4.4-zipapp.tar",
                            "eb590691841f7fad3fc3ad8fd5db4ccb87849fe7948e62b28ece7a4ee48cc851", 430080};
static const Remote kProton = {"https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton11-20/GE-Proton11-20-x86_64.tar.gz",
                               "7a5212a5ef8329daebd726afa45db6281f8e9d7d7b1f9da17db3020f8c22bff1", 599302131};
static const char kProtonFolder[] = "GE-Proton11-20-x86_64";

uint64_t Needs::downloads() const { return (umu ? 0 : kUmu.size) + (proton.empty() ? kProton.size : 0); }

Needs readNeeds(const std::string &said) {
    Needs n;
    for (auto &line : split(said, '\n')) {
        const std::string l = trim(line);
        const size_t at = l.find(':');
        if (at == std::string::npos) continue;
        const std::string key = l.substr(0, at), value = trim(l.substr(at + 1));
        if (value.empty() || value == "MISSING") continue;
        if (key == "umu-run") n.umu = true;
        if (key == "proton") n.proton = value;
        if (key == "prefix init") n.prefix = value == "yes";
    }
    return n;
}

static Start script(const Paths &p, const std::string &name, std::vector<std::string> args) {
    Start s;
    s.argv = {"bash", (p.engine / "linux" / name).string()};
    s.argv.insert(s.argv.end(), args.begin(), args.end());
    // A umu-run that was installed just now is found too.
    s.set["PATH"] = envText("PATH") + ":" + envText("HOME") + "/.local/bin";
    return s;
}

Needs checkNeeds(const Paths &p) {
    std::string said;
    if (!capture(script(p, "setup.sh", {"--check"}), said)) throw Fail("The engine's setup check failed: " + trim(said).substr(0, 400));
    Needs n = readNeeds(said);
    for (const char *program : {"python3", "winetricks", "cabextract"}) if (!onPath(program)) n.programs.push_back(program);
    return n;
}

// Unpacks `what` from a tar file as `to`, which appears when it is whole.
static void unpack(const fs::path &file, const std::string &what, const fs::path &to, const Report &report) {
    report.say("Unpacking " + text(file.filename()));
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    const fs::path work = hiddenName(to.parent_path(), "olive");
    fs::create_directories(work, ec);
    if (ec) throw Fail("Could not write to " + text(to.parent_path()) + ": " + ec.message() + ".");
    struct Clean {
        fs::path dir;
        ~Clean() { std::error_code e; fs::remove_all(dir, e); }
    } clean{work};
    Start s;
    s.argv = {"tar", "-xf", file.string(), "-C", work.string(), what};
    runToEnd(s, [](const std::string &) {}, report.stopped);
    replaceFile(work / what, to);
}

static std::string installPrograms(const std::vector<std::string> &programs, const Report &report) {
    std::string how, names, script_ = "failed=0";
    for (auto &[name, command] : {std::pair<const char *, const char *>{"pacman", "pacman -S --needed --noconfirm"}, {"apt-get", "apt-get install -y"},
                                  {"dnf", "dnf install -y"}, {"zypper", "zypper --non-interactive install"}})
        if (how.empty() && onPath(name)) how = command;
    for (auto &p : programs) {
        names += (names.empty() ? "" : ", ") + p;
        // One that the distribution does not have stops no other.
        script_ += "; " + how + " " + (p == "python3" && startsWith(how, "pacman") ? "python" : p) + " || failed=1";
    }
    if (how.empty()) return "Olive does not know this system's package manager. Install " + names + " yourself.";
    report.say("Installing " + names + " (the system asks for your password)");
    Start s;
    s.argv = {"pkexec", "sh", "-c", script_ + "; exit $failed"};
    try {
        runToEnd(s, report.say, report.stopped);
    } catch (const Fail &e) {
        if (report.stopped()) throw;
        return "Not everything could be installed (" + names + "): " + e.what();
    }
    return "";
}

std::string installNeeds(const Paths &p, const Needs &needs, const Report &report) {
    std::string note;
    std::error_code ec;
    const fs::path home = env("HOME");
    if (!needs.programs.empty()) note = installPrograms(needs.programs, report);
    if (!needs.umu) {
        if (!onPath("python3")) throw Fail("Python 3 is needed first. Install python3 with your package manager and try again.");
        const fs::path file = p.downloads() / "umu-launcher.tar";
        report.say("Downloading umu-launcher");
        download(kUmu, file, report);
        unpack(file, "umu/umu-run", home / ".local/bin/umu-run", report);
        fs::remove(file, ec);
    }
    if (needs.proton.empty()) {
        const fs::path file = p.downloads() / "GE-Proton.tar.gz";
        report.say("Downloading Proton");
        download(kProton, file, report);
        report.progress(0, 0);
        unpack(file, kProtonFolder, home / ".local/share/Steam/compatibilitytools.d" / kProtonFolder, report);
        fs::remove(file, ec);
    }
    report.progress(0, 0);
    report.say("Preparing Proton for the game");
    std::vector<std::string> args;
    // Wine's own shader compiler is used then, which the engine supports.
    if (!onPath("winetricks") || !onPath("cabextract")) args.push_back("--skip-d3dcompiler");
    runToEnd(script(p, "setup.sh", args), report.say, report.stopped);
    return note;
}
#endif
