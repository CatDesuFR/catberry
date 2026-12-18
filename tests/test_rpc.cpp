#include "../src/rpc.h"
#include "test.h"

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
}
