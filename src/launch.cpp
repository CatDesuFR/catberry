#include "launch.h"

#include "dialogs.h"

#include "addon_bundle.h"
#include "cdp.h"
#include "covers.h"
#include "net.h"
#include "paths.h"
#include "proc.h"
#include "rpc.h"
#include "spotify_find.h"
#include "store.h"
#include "util.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
FILE *g_log = nullptr;

void logf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (g_log) {
        vfprintf(g_log, fmt, ap);
        fputc('\n', g_log);
        fflush(g_log);
    }
    va_end(ap);
}

void openLog(const Paths &p) {
    fs::create_directories(p.data);
    g_log = std::fopen((fs::path(p.data) / "launch.log").string().c_str(), "w");
}

struct Lock {
    int pid = 0, port = 0;
};

fs::path lockPath(const Paths &p) { return fs::path(p.data) / "launch.lock"; }

Lock readLock(const Paths &p) {
    Lock l;
    std::ifstream in(lockPath(p));
    in >> l.pid >> l.port;
    return l;
}

void writeLock(const Paths &p, int port) {
    std::ofstream(lockPath(p)) << currentPid() << ' ' << port << '\n';
}

void removeLock(const Paths &p, int port) {
    std::error_code ec;
    Lock l = readLock(p);
    if (l.pid == currentPid() && l.port == port) fs::remove(lockPath(p), ec);
}

bool portAnswers(int port) { return port > 0 && !httpGetLocal(port, "/json/version", 1000).empty(); }

std::vector<std::string> withArgs(std::vector<std::string> cmd, const std::vector<std::string> &extra) {
    cmd.insert(cmd.end(), extra.begin(), extra.end());
    return cmd;
}

// Waits for Spotify's page to come up on the port and connects to it.
bool connectWhenReady(Cdp &cdp, int port, int timeoutMs) {
    std::string err;
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < end) {
        if (cdp.connect(port, 2000, err)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
    logf("connect failed: %s", err.c_str());
    return false;
}

void inject(Cdp &cdp) {
    cdp.call("Runtime.enable");
    cdp.call("Page.enable");
    cdp.call("Runtime.addBinding", {{"name", "__spotifyaoCall"}});
    cdp.call("Runtime.addBinding", {{"name", "__spotifyaoReload"}});  // Ctrl+R
    cdp.call("Page.addScriptToEvaluateOnNewDocument", {{"source", kAddonBundle}});
    cdp.call("Fetch.enable", {{"patterns", json::array({{{"urlPattern", "https://xpui.app.spotify.com/spotifyao/*"},
                                                          {"requestStage", "Request"}}})}});
    cdp.call("Runtime.evaluate", {{"expression", kAddonBundle}});
}

void evalInPage(Cdp &cdp, const std::string &expr) { cdp.send("Runtime.evaluate", {{"expression", expr}}); }

void serveCover(Cdp &cdp, const Paths &paths, const json &params) {
    std::string range;
    json reqHeaders = params["request"].value("headers", json::object());
    for (auto &[k, v] : reqHeaders.items())
        if ((k == "Range" || k == "range") && v.is_string()) range = v;
    CoverResponse r = coverResponse((fs::path(paths.data) / "covers").string(), params["request"].value("url", ""), range);
    json headers = json::array();
    for (auto &[k, v] : r.headers) headers.push_back({{"name", k}, {"value", v}});
    cdp.send("Fetch.fulfillRequest", {{"requestId", params["requestId"]},
                                      {"responseCode", r.status},
                                      {"responseHeaders", headers},
                                      {"body", base64Encode(r.body)}});
}

void handleCall(Cdp &cdp, Store &store, const std::string &payload) {
    json req = json::parse(payload, nullptr, false);
    json id = req.is_object() ? req.value("id", json()) : json();
    evalInPage(cdp, "window.__spotifyao&&__spotifyao.ack(" + id.dump() + ")");
    RpcContext ctx{store, [&cdp, id](double f) {
                       evalInPage(cdp, "window.__spotifyao&&__spotifyao.progress(" + id.dump() + "," + std::to_string(f) + ")");
                   }};
    json reply = dispatchRpc(payload, ctx);
    if (!reply.value("ok", false)) logf("rpc %s failed: %s", req.value("method", "?").c_str(), reply.value("error", "").c_str());
    evalInPage(cdp, "window.__spotifyao&&__spotifyao.reply(" +
                        reply.dump(-1, ' ', false, json::error_handler_t::replace) + ")");
}

// Serves the add-on until Spotify goes away.
void serve(Cdp &cdp, Store &store) {
    while (cdp.connected()) {
        auto ev = cdp.nextEvent(500);
        if (!ev) continue;
        std::string method = ev->value("method", "");
        const json &params = (*ev)["params"];
        if (method == "Runtime.bindingCalled" && params.value("name", "") == "__spotifyaoCall") {
            std::string payload = params.value("payload", "");
            std::thread([&cdp, &store, payload] { handleCall(cdp, store, payload); }).detach();
        } else if (method == "Runtime.bindingCalled" && params.value("name", "") == "__spotifyaoReload") {
            logf("Ctrl+R: reloading Spotify");
            cdp.send("Page.reload", json::object());
        } else if (method == "Fetch.requestPaused") {
            serveCover(cdp, store.paths(), params);
        }
    }
}

struct Started {
    std::optional<Spotify> spotify;
    int port = 0;
    bool startedSpotify = false;
};

// Gets Spotify running with our port: reuses a running one that has it, restarts one that doesn't.
// Returns port 0 on failure (message on stderr / log).
Started ensureSpotify(const Paths &paths, const std::vector<std::string> &args, bool &forwardedOnly) {
    Started st;
    forwardedOnly = false;
    st.spotify = findSpotify(realFindEnv());
    if (!st.spotify) {
        std::fprintf(stderr, "Spotify isn't installed.\n");
        logf("Spotify not found");
        return st;
    }
    logf("Spotify: %s", kindName(st.spotify->kind));

    Lock lock = readLock(paths);
    if (spotifyRunning(*st.spotify) && portAnswers(lock.port)) {
        if (pidAlive(lock.pid) && lock.pid != currentPid()) {
            // Another launcher is serving it: just hand Spotify our arguments.
            spawnDetached(withArgs(st.spotify->command, args));
            forwardedOnly = true;
            logf("already running with helper %d; forwarded", lock.pid);
            return st;
        }
        st.port = lock.port; // the helper died; take over
        logf("adopting running Spotify on port %d", st.port);
        return st;
    }
    if (spotifyRunning(*st.spotify)) {
        logf("Spotify running without our port; restarting it");
        if (!closeSpotify(*st.spotify, 10000)) {
            std::fprintf(stderr, "Couldn't close Spotify to restart it with spotifyao.\n");
            return st;
        }
    }
    int port = freeLocalPort();
    std::vector<std::string> cmd = withArgs(st.spotify->command, {"--remote-debugging-port=" + std::to_string(port),
                                                                   "--remote-allow-origins=http://127.0.0.1:" + std::to_string(port)});
    if (!spawnDetached(withArgs(cmd, args))) {
        std::fprintf(stderr, "Couldn't start Spotify.\n");
        return st;
    }
    st.port = port;
    st.startedSpotify = true;
    logf("started Spotify on port %d", port);
    return st;
}
} // namespace

int runLaunch(const std::vector<std::string> &args) {
    Paths paths = defaultPaths();
    openLog(paths);
    // One launcher at a time decides how Spotify is started (a double-click
    // starts two); the next one waits, then finds this helper and forwards.
    fs::create_directories(paths.data);
    LaunchGuard guard;
    if (!guard.acquire((fs::path(paths.data) / "launch.guard").string(), 90000)) logf("another launch is stuck; going on");
    bool forwarded = false;
    Started st = ensureSpotify(paths, args, forwarded);
    if (forwarded) return 0;
    if (!st.port) {
        // Whatever went wrong, the user still gets Spotify.
        if (st.spotify && !spotifyRunning(*st.spotify)) spawnDetached(withArgs(st.spotify->command, args));
        return 1;
    }
    Store store(paths);
    registerBuiltinRpc();
    Cdp cdp;
    if (!connectWhenReady(cdp, st.port, 60000)) {
        std::string hint = st.spotify ? launchFailureHint(st.spotify->kind) : "";
        if (!hint.empty()) {
            logf("%s", hint.c_str());
            showMessage("spotifyao", hint);
        }
        return 1;
    }
    writeLock(paths, st.port);
    guard.release();
    try {
        inject(cdp);
    } catch (const std::exception &e) {
        logf("inject failed: %s", e.what());
        removeLock(paths, st.port);
        return 1;
    }
    logf("injected; serving");
    serve(cdp, store);
    logf("Spotify closed");
    removeLock(paths, st.port);
    return 0;
}

int runProbe() {
    Paths paths = defaultPaths();
    openLog(paths);
    bool forwarded = false;
    Started st = ensureSpotify(paths, {}, forwarded);
    if (forwarded) {
        std::printf("Spotify is already running with spotifyao's helper (port %d).\n", readLock(paths).port);
        return 0;
    }
    if (!st.port) return 1;
    writeLock(paths, st.port);
    Store store(paths);
    registerBuiltinRpc();
    Cdp cdp;
    int code = 1;
    if (!connectWhenReady(cdp, st.port, 60000)) {
        std::printf("fail: Spotify's page never came up on port %d\n", st.port);
    } else {
        try {
            inject(cdp);
            std::thread server([&] { serve(cdp, store); });
            server.detach();
            json title = cdp.call("Runtime.evaluate", {{"expression", "document.title"}, {"returnByValue", true}});
            json url = cdp.call("Runtime.evaluate", {{"expression", "location.href"}, {"returnByValue", true}});
            json pong = cdp.call("Runtime.evaluate", {{"expression", "__spotifyao.call('ping')"},
                                                      {"awaitPromise", true},
                                                      {"returnByValue", true}});
            json version = json::parse(httpGetLocal(st.port, "/json/version", 2000), nullptr, false);
            bool ok = pong["result"].value("value", json()) == "pong";
            std::printf("%s: %s, %s, title \"%s\", rpc %s\n", ok ? "ok" : "fail",
                        version.is_object() ? version.value("Browser", "?").c_str() : "?",
                        url["result"].value("value", "?").c_str(), title["result"].value("value", "?").c_str(),
                        ok ? "ok" : pong.dump().c_str());
            code = ok ? 0 : 1;
        } catch (const std::exception &e) {
            std::printf("fail: %s\n", e.what());
        }
    }
    if (st.startedSpotify) closeSpotify(*st.spotify, 10000);
    removeLock(paths, st.port);
    return code;
}
