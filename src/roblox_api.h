// Typed access to Roblox's public API for the Games panel. Network calls go
// through an injectable Fetcher so the parsing and orchestration are unit-tested
// without the network. The session cookie rides only in Request.cookie (sent as
// a header), never in a URL.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace roblox {

struct GameInfo {
    std::string universeId, placeId, name, creator;
    long long playing = 0, up = 0, down = 0;
};
struct UserInfo {
    std::string userId, name, displayName;
};
struct FriendPresence {
    std::string userId, name, placeId, universeId, lastLocation;
    int presenceType = 0; // 0 offline, 1 online (website), 2 in-game, 3 in-Studio
};

struct Request {
    std::string method, url, cookie, csrfToken, body;
};
struct Response {
    int status = 0;
    std::string body, csrfToken;
};
using Fetcher = std::function<bool(const Request &, Response &)>;

// The real network fetcher (wraps authedRequest).
Fetcher liveFetcher();

// Pure parsers — false on malformed or empty payloads.
bool parseUniverseId(const std::string &json, std::string &universeId);
bool parseGameInfo(const std::string &details, const std::string &votes, GameInfo &out);
bool parseUser(const std::string &json, UserInfo &out);
bool parseUserByUsername(const std::string &json, UserInfo &out);
bool parsePresence(const std::string &json, std::vector<FriendPresence> &out);
bool parseFriends(const std::string &json, std::vector<UserInfo> &out);

// Orchestration — `error` filled on failure; a login-required failure says so.
bool lookupGame(const Fetcher &, const std::string &cookie, const std::string &placeId, GameInfo &out, std::string &error);
bool lookupUserById(const Fetcher &, const std::string &userId, UserInfo &out, std::string &error);
bool lookupUserByName(const Fetcher &, const std::string &username, UserInfo &out, std::string &error);
bool castVote(const Fetcher &, const std::string &cookie, const std::string &universeId, bool like, std::string &error);
bool myFriendsPresence(const Fetcher &, const std::string &cookie, std::vector<FriendPresence> &out, std::string &error);

// Search-bar heuristic: all-digits is an id; otherwise a username, in user mode.
enum class Query { GameId, UserId, Username, Invalid };
Query classifyQuery(const std::string &text, bool userMode);

} // namespace roblox
