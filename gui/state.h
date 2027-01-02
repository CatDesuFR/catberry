// What the window knows, and the work it has done outside of drawing.
#pragma once

#include "../src/engine.h"
#include "../src/needs.h"
#include "../src/picture.h"
#include "../src/saves.h"
#include "../src/share.h"
#include "../src/sound.h"
#include "widgets.h"

#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>

using Clock = std::chrono::steady_clock;

struct Progress {
    std::mutex lock;
    std::string text;
    uint64_t done = 0, all = 0;
    std::atomic<bool> stop{false};
};
// Runs on a thread of its own and gives back what to do in the window afterwards.
using Then = std::function<void()>;
struct Job {
    std::string name;
    std::shared_ptr<Progress> progress;
    std::future<Then> result;
    bool big = false;  // has a place in the bottom bar, and the player can stop it
};
void work(const std::string &name, std::function<Then(const Report &)> what, bool big = false);
bool working(const std::string &name);
bool installing();

void toast(const std::string &text, bool bad = false);
// A question over everything. `text` may be long. With `label` there is a line to type in.
struct Ask {
    std::string title, text, yes = "OK", no = "Cancel";
    std::function<void(const std::string &)> then;
    std::string label, value;
    std::function<void()> body;  // drawn between the text and the buttons
    bool danger = false;
    std::function<void()> otherwise;
    std::string other;           // a third button, before `yes`
};
void ask(Ask a);
// The system's dialog; `then` is not called when it was closed.
void pick(Pick what, const std::string &title, const std::string &kind, const std::vector<std::string> &endings,
          std::function<void(const std::vector<fs::path> &)> then, const std::string &name = "");

struct App {
    Paths paths;
    Config config, saved;
    std::unique_ptr<GameSettings> settings;
    std::unique_ptr<State> state;
    Values before;  // the settings as they are in the files
    Packs packs;
    int packsRead = 0;  // how often
    Resolved resolved;
    Game game;
    bool haveGame = false;
    std::string gameProblem;
    Card card;
    Needs needs;
    bool needsKnown = false;
    std::string engine;  // engineVersion
    std::vector<Slot> slots;
    std::string page = "play";
    std::unique_ptr<Child> child;
    bool running = false, mayLoad = false;  // mayLoad: it was started with loading allowed
    bool minimized = false;
    std::string trouble;
    std::vector<fs::path> troubleFiles;
};
extern App g;

bool dirty();
bool save();       // false: it said why
void discard();
void reload();     // settings, mods and slots from the disk
void rescan();     // only the mods
void findGame();   // reads config.game
std::string titleId();
void play();
bool ready(std::string &missing);  // can the game be started?
void installAll();
Setup setupNow();
void chooseGame();
void searchGames();
std::string ownPackId(const std::string &base);

void pagePlay();
void pageSlots();
void pageSkies();
void pageSounds();
void pageMods();
void pageGraphics();
void pageControls();
void pageInGame();
void pageSaves();
void pageShare();
void pageLook();
void pageAbout();
// One setting of the game.
void optionRow(const Option &o);

struct PageInfo {
    const char *id, *name, *about;
    Icon icon;
    void (*draw)();
};
const std::vector<PageInfo> &allPages();
std::vector<const PageInfo *> orderedPages(bool withHidden);

// A picture made anew while it is changed.
struct Texture {
    ImTextureID id = 0;
    int w = 0, h = 0;
    void set(const Picture &p);
    void clear();
};
// The skies read so far, small. Reads `id` on a thread the first time; nullptr until then.
const Cube *skyCube(const std::string &id);
void forgetSky(const std::string &id);
void freePictures();
bool backdropBusy();
void backdrop();
