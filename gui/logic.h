// The parts of the catberry window that don't draw: what to run, what a
// command is asking, version rows, the creators list. Unit-tested.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

// A yes/no question the launcher printed and is waiting on.
enum class Prompt { None, YesNoDefaultNo, YesNoDefaultYes };
// `output` is everything printed so far; only an unfinished last line counts.
Prompt detectPrompt(const std::string &output);

// The loading bar: the launcher prints "@catberry-progress PERCENT WHAT" lines.
struct Progress {
    bool any = false;
    int percent = -1;  // -1: not known
    std::string what;
};
Progress latestProgress(const std::string &output);
// The output without those lines, for the log.
std::string withoutProgress(const std::string &output);

// A button on a tool's card: runs `catberry ARGS...`. Detached ones (opening a
// tool's own window) are started and left running; the others show their
// output in the log.
struct ToolAction {
    std::string label;
    std::vector<std::string> args;
    bool detached = false;
};
// `vskmList` is the output of `catberry vskm -list` (only used for vskm).
std::vector<ToolAction> toolActions(const std::string &tool, bool windows, const std::string &vskmList);

// Whether a tool gets a card on this system (the launcher itself doesn't).
bool toolOnPlatform(const std::string &tool, bool windows);

struct VersionRow {
    std::string installed, newest;
    bool updatable = false;  // installed and older than the newest
};
VersionRow versionRow(const std::string &installed, const std::vector<std::string> &published);

struct GuiCreator {
    std::string name, handle, bio, avatar, wallpaper, song, songTitle;
    std::vector<std::pair<std::string, std::string>> links;  // label, url
};
// creators/creators.json. False (and `out` untouched) if it isn't valid or an
// entry has no name.
bool parseCreators(const std::string &json, std::vector<GuiCreator> &out);

// `catberry -v`: tool name -> version ("?" when unknown); not-installed tools are left out.
std::map<std::string, std::string> parseVersionsOutput(const std::string &text);

struct GuiRelease {
    std::string tag, name, date, url;  // date: YYYY-MM-DD
};
// GitHub's releases list (newest first, as GitHub sends it). False if it isn't one.
bool parseReleaseList(const std::string &json, std::vector<GuiRelease> &out);
// The versions released for one tool ("cbmm-v1.1.12" -> "1.1.12").
std::vector<std::string> publishedVersions(const std::vector<GuiRelease> &releases, const std::string &tool);

// Title Case for the window's labels: the first letter of each word is made a
// capital; the rest is kept ("GitHub", "CS2"). Words start after a space, '(',
// '-' or '/', never after an apostrophe ("Don't").
std::string titled(const std::string &text);

// The question the command is waiting on, for the dialog: the unfinished last
// line (or what came after `answeredAt`, the output length when the previous
// question was answered, if that is later) without its "[y/N]" / "[Y/n]".
std::string questionText(const std::string &output, size_t answeredAt);
