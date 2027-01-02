// The settings of the game: the list comes from the engine's own F10 menu
// (assets/settings.json), the values from its files.
#pragma once

#include "paths.h"

#include <map>
#include <set>

struct Option {
    std::string tab, section, key, file, label, about, usual, env;
    bool advanced = false, restart = false;
    std::vector<std::pair<std::string, std::string>> values;  // as in the file, as shown
};
struct Action {
    std::string key, usual;
    std::vector<std::string> aliases;
};
struct Bind {
    std::string scene, section, label;
    bool twice = false;  // the key is pressed twice
    std::vector<Action> actions;
    Action axis;         // no key: none
    bool minus = false;  // which half of the axis
};
struct PadKey {
    std::string key, label, about, usual, classic;
    std::vector<std::string> aliases;
};
struct SettingsList {
    std::vector<Option> options;
    std::vector<Bind> binds;
    std::vector<PadKey> pad;
    std::vector<std::string> keys;
    const Option *find(const std::string &key) const;
};
const SettingsList &settingsList();

// A file of `key = value` lines. Only the values that change are replaced; the rest stays
// as it was, byte for byte.
class Lines {
public:
    enum Kind { Settings, Menu, Controls, Options };
    Lines(Kind kind, const fs::path &file);  // throws Fail when it is there and cannot be read
    std::string get(const std::string &key) const;  // "" when it is not in it
    bool has(const std::string &key) const;
    void set(const std::string &key, const std::string &value);
    void remove(const std::string &key);
    bool changed() const { return text() != before_; }
    bool outside() const { return readOrEmpty(file_, 8u << 20) != before_; }  // the file is another one now
    void save();
    std::string text() const;

private:
    bool entry(const std::string &line, std::string &key, size_t &from, size_t &to) const;
    void insert(size_t at, const std::string &line);
    Kind kind_;
    fs::path file_;
    std::string bom_, before_;
    std::vector<std::string> lines_;  // with their endings
};

// Every setting at once: what the window shows, a slot keeps and a preset shares. A key at
// its usual value is not in it. "options" keys by name, keys of the keyboard as
// "key:<action>", "profile" as "key:profile".
using Values = std::map<std::string, std::string>;

class GameSettings {
public:
    GameSettings(const Paths &paths, const std::string &titleId);
    std::string get(const Option &o) const;  // "" for the usual value
    void set(const Option &o, const std::string &value);
    // Keys: what is pressed for it, as "W" or "W, Up"; "none" when nothing is.
    std::string get(const Bind &b) const;
    void set(const Bind &b, const std::string &keys);
    bool usual(const Bind &b) const;
    std::string get(const PadKey &k) const;
    void set(const PadKey &k, const std::string &keys);
    std::string profile() const;
    void setProfile(const std::string &name);
    void resetKeys();
    // A variable set by hand wins over the setting; its name, or "".
    std::string fixedBy(const Option &o) const;

    Values all() const;
    // Leaves out what is not in the list; says how many that were. `own`: from this player's
    // own slot, where a value typed into the file by hand may stay.
    int put(const Values &values, bool resetRest, bool own = false);
    bool changed() const;
    bool outside() const;  // something else wrote to the files since they were read
    void save();

private:
    std::string action(const Action &a) const;
    void setAction(const Action &a, const std::string &value);
    Lines &file(const Option &o);
    const Lines &file(const Option &o) const;
    Lines settings_, menu_, controls_;
    std::set<std::string> fixed_;
};

// A frame limit typed as a number instead of one from the list.
bool typedRate(const std::string &key, const std::string &value);

// "W, Up" as names the engine knows, or Fail.
std::string checkKeys(const std::string &keys);
