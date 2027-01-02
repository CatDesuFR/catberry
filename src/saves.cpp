#include "saves.h"

#include "packs.h"
#include "zip.h"

#include <algorithm>

static const char *const kParts[] = {"saves", "storage"};

bool hasSaves(const Paths &p, const std::string &id) {
    for (auto part : kParts) if (!filesIn(p.data / id / part).empty()) return true;
    return false;
}

std::vector<SaveCopy> saveCopies(const Paths &p) {
    std::vector<SaveCopy> out;
    std::error_code ec;
    for (const fs::path &dir : {p.saveCopies(), p.saveCopies() / "auto"})
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = text(it->path().filename());
            if (!it->is_regular_file(ec) || !endsWith(name, ".zip") || startsWith(name, ".")) continue;
            out.push_back({it->path(), timeText(it->path()), endsWith(name, "-auto.zip") ? "the game" : name.find("before") != std::string::npos ? "before putting back" : "you", fs::file_size(it->path(), ec)});
        }
    std::sort(out.begin(), out.end(), [](auto &a, auto &b) { return a.when != b.when ? a.when > b.when : a.file.filename() > b.file.filename(); });
    return out;
}

fs::path copySaves(const Paths &p, const std::string &id, const std::string &why) {
    if (!hasSaves(p, id)) throw Fail("There is no save yet.");
    fs::path to = p.saveCopies() / ("saves-" + stamp() + why + ".zip");
    std::error_code ec;
    for (int n = 2; fs::exists(to, ec); n++) to = p.saveCopies() / ("saves-" + stamp() + why + "-" + std::to_string(n) + ".zip");
    ZipOut zip(to);
    for (auto part : kParts) {
        zip.addFolder(id + "/" + part);
        for (auto &f : filesIn(p.data / id / part)) {
            std::string data;
            if (!readFile(p.data / id / part / path8(f), data, 2000ull << 20)) throw Fail("Could not read the save " + f + ".");
            zip.add(id + "/" + part + "/" + f, data);
        }
    }
    zip.finish();
    return to;
}

void restoreSaves(const Paths &p, const std::string &id, const fs::path &copy) {
    const Zip zip(copy);
    if (!zip.ok()) throw Fail("That copy is damaged.");
    const fs::path home = p.data / id, staged = hiddenName(home, "restore");
    std::error_code ec;
    struct Clean {
        fs::path dir;
        ~Clean() { std::error_code e; fs::remove_all(dir, e); }
    } clean{staged};
    int files = 0;
    for (auto &e : zip.entries()) {
        const std::string name = innerPath(e.name);
        const size_t a = name.find('/'), b = name.find('/', a + 1);
        if (name.empty() || e.link || a == std::string::npos) throw Fail("That is not a copy of saves.");
        const std::string part = name.substr(a + 1, b == std::string::npos ? b : b - a - 1);
        if (part != kParts[0] && part != kParts[1]) throw Fail("That is not a copy of saves.");
        if (name.substr(0, a) != id) throw Fail("That copy is of another game.");
        if (e.name.back() == '/' || b == std::string::npos) continue;
        std::string data;
        if (!zip.read(e, data, 2000ull << 20)) throw Fail("That copy is damaged at " + name + ".");
        writeWhole(staged / path8(name.substr(a + 1)), data);
        files++;
    }
    if (!files) throw Fail("That copy is empty.");
    if (hasSaves(p, id)) copySaves(p, id, "-before");
    // Both parts are exchanged, or none.
    const fs::path old = hiddenName(home, "before");
    Clean cleanOld{old};
    fs::create_directories(old, ec);
    for (auto part : kParts) fs::create_directories(staged / part, ec);
    for (int i = 0; i < 2; i++) {
        if (fs::exists(home / kParts[i], ec)) fs::rename(home / kParts[i], old / kParts[i], ec);
        if (!ec) fs::rename(staged / kParts[i], home / kParts[i], ec);
        if (!ec) continue;
        const std::string why = ec.message();
        for (int k = i; k >= 0; k--)
            if (fs::exists(old / kParts[k])) { std::error_code e; fs::remove_all(home / kParts[k], e); fs::rename(old / kParts[k], home / kParts[k], e); }
        throw Fail("The saves are in use: " + why + ". Close the game first.");
    }
}
