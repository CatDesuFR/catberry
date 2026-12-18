#include "rpc.h"

#include "themes.h"

#include "media.h"

#include <map>
#include <mutex>
#include <stdexcept>

using nlohmann::json;

namespace {
std::map<std::string, RpcFn> &table() {
    static std::map<std::string, RpcFn> t;
    return t;
}
std::mutex g_tableMu;
} // namespace

void registerRpc(const std::string &name, RpcFn fn) {
    std::lock_guard<std::mutex> lock(g_tableMu);
    table()[name] = std::move(fn);
}

void registerBuiltinRpc() {
    registerRpc("ping", [](const json &, RpcContext &) -> json { return "pong"; });
    registerMediaRpc();
    registerEditsRpc();
    registerThemesRpc();
    registerRpc("getPlaylists", [](const json &, RpcContext &ctx) -> json { return ctx.store.readJson("playlists.json"); });
    registerRpc("setPlaylists", [](const json &args, RpcContext &ctx) -> json {
        if (!args.at(0).is_object()) throw std::runtime_error("playlists must be an object");
        ctx.store.writeJson("playlists.json", args.at(0));
        return true;
    });
}

json dispatchRpc(const std::string &request, RpcContext &ctx) {
    json req = json::parse(request, nullptr, false);
    if (req.is_discarded() || !req.is_object() || !req.contains("method") || !req["method"].is_string())
        return {{"id", nullptr}, {"ok", false}, {"error", "bad request"}};
    json id = req.value("id", json());
    std::string method = req["method"];
    RpcFn fn;
    {
        std::lock_guard<std::mutex> lock(g_tableMu);
        auto it = table().find(method);
        if (it != table().end()) fn = it->second;
    }
    if (!fn) return {{"id", id}, {"ok", false}, {"error", "unknown method " + method}};
    try {
        return {{"id", id}, {"ok", true}, {"result", fn(req.value("args", json::array()), ctx)}};
    } catch (const std::exception &e) {
        return {{"id", id}, {"ok", false}, {"error", e.what()}};
    }
}
