#include "../src/rpc.h"
#include "test.h"

#include <chrono>
#include <filesystem>
#include <stdexcept>

void testRpc() {
    Store store(Paths{"/nonexistent/data", "/nonexistent/music"});
    RpcContext ctx{store, [](double) {}};
    registerBuiltinRpc();
    registerRpc("boom", [](const nlohmann::json &, RpcContext &) -> nlohmann::json { throw std::runtime_error("it broke"); });

    nlohmann::json r = dispatchRpc(R"({"id":1,"method":"ping","args":[]})", ctx);
    CHECK(r == nlohmann::json::parse(R"({"id":1,"ok":true,"result":"pong"})"));

    r = dispatchRpc(R"({"id":2,"method":"nope","args":[]})", ctx);
    CHECK(r == nlohmann::json::parse(R"({"id":2,"ok":false,"error":"unknown method nope"})"));

    r = dispatchRpc("{not json", ctx);
    CHECK(r == nlohmann::json::parse(R"({"id":null,"ok":false,"error":"bad request"})"));

    r = dispatchRpc(R"({"id":3,"method":"boom","args":[]})", ctx);
    CHECK(r == nlohmann::json::parse(R"({"id":3,"ok":false,"error":"it broke"})"));

    // Local songs per playlist are kept in playlists.json.
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                ("sao-rpc-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Store real(Paths{dir.string(), (dir / "music").string()});
    RpcContext rctx{real, [](double) {}};
    r = dispatchRpc(R"({"id":4,"method":"getPlaylists","args":[]})", rctx);
    CHECK(r["ok"] == true && r["result"] == nlohmann::json::object());
    r = dispatchRpc(R"({"id":5,"method":"setPlaylists","args":[{"spotify:playlist:x":[{"id":"1","localUri":"spotify:local:a","after":null,"fallback":[]}]}]})", rctx);
    CHECK(r["ok"] == true);
    r = dispatchRpc(R"({"id":6,"method":"getPlaylists","args":[]})", rctx);
    CHECK(r["result"]["spotify:playlist:x"][0]["localUri"] == "spotify:local:a");
    CHECK(std::filesystem::exists(dir / "playlists.json"));
    std::filesystem::remove_all(dir);
}
