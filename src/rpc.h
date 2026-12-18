#pragma once
// The add-on's requests to the helper: {"id","method","args"} in, {"id","ok","result"|"error"} out.
#include "store.h"

#include <functional>
#include <json.hpp>
#include <string>

struct RpcContext {
    Store &store;
    std::function<void(double)> progress; // 0..1, shown by the add-on while a request runs
};

using RpcFn = std::function<nlohmann::json(const nlohmann::json &args, RpcContext &ctx)>;

void registerRpc(const std::string &name, RpcFn fn);
// ping, and every method the other parts of the helper add.
void registerBuiltinRpc();
nlohmann::json dispatchRpc(const std::string &request, RpcContext &ctx);
