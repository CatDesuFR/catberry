#include "roblox_api.h"

#include "fetch.h"
#include "safejson.h"

#include <cctype>

namespace roblox {

namespace {

using nlohmann::json;

// Roblox ids come back as JSON numbers (sometimes strings); keep them as text.
std::string idStr(const json &v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number_unsigned()) return std::to_string(v.get<unsigned long long>());
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    return {};
}

long long numOr(const json &parent, const char *key, long long fallback) {
    if (parent.contains(key) && parent[key].is_number()) return parent[key].get<long long>();
    return fallback;
}

std::string strOr(const json &parent, const char *key) {
    if (parent.contains(key) && parent[key].is_string()) return parent[key].get<std::string>();
    return {};
}

// A request through the Fetcher with the session cookie attached (header only).
bool call(const Fetcher &fetch, const std::string &method, const std::string &url, const std::string &cookie,
          const std::string &body, Response &resp) {
    Request req;
    req.method = method;
    req.url = url;
    req.cookie = cookie;
    req.body = body;
    return fetch(req, resp);
}

// Maps a failed HTTP status to a human message; returns false on failure.
bool statusOk(int status, std::string &error) {
    if (status >= 200 && status < 300) return true;
    if (status == 429) error = "Roblox is rate-limiting right now; try again in a moment.";
    else if (status == 401 || status == 403) error = "Sign in to Roblox in Sober first.";
    else error = "Roblox request failed (" + std::to_string(status) + ").";
    return false;
}

// Sends an authenticated state-changing request; Roblox answers an unprimed
// write with 403 and a fresh CSRF token, so retry exactly once with it.
// Returns false only when the fetcher couldn't run at all.
bool authedWrite(const Fetcher &fetch, const std::string &method, const std::string &url, const std::string &cookie,
                 const std::string &body, Response &resp) {
    Request req;
    req.method = method;
    req.url = url;
    req.cookie = cookie;
    req.body = body;
    if (!fetch(req, resp)) return false;
    if (resp.status == 403 && !resp.csrfToken.empty()) {
        req.csrfToken = resp.csrfToken;
        if (!fetch(req, resp)) return false;
    }
    return true;
}

} // namespace

Fetcher liveFetcher() {
    return [](const Request &req, Response &resp) {
        HttpResult r;
        const bool ran = authedRequest(req.method, req.url, req.cookie, req.csrfToken, req.body, r);
        resp.status = r.status;
        resp.body = r.body;
        resp.csrfToken = r.csrfToken;
        return ran;
    };
}

bool parseUniverseId(const std::string &text, std::string &universeId) {
    const auto j = parseUntrusted(text);
    if (j.is_discarded() || !j.is_object() || !j.contains("universeId")) return false;
    universeId = idStr(j["universeId"]);
    return !universeId.empty();
}

bool parseGameInfo(const std::string &details, const std::string &votes, GameInfo &out) {
    const auto d = parseUntrusted(details);
    if (d.is_discarded() || !d.is_object() || !d.contains("data") || !d["data"].is_array() || d["data"].empty())
        return false;
    const auto &g = d["data"][0];
    out.name = strOr(g, "name");
    if (out.name.empty()) return false;
    if (g.contains("id")) out.universeId = idStr(g["id"]);
    if (g.contains("rootPlaceId")) out.placeId = idStr(g["rootPlaceId"]);
    if (g.contains("creator") && g["creator"].is_object()) out.creator = strOr(g["creator"], "name");
    out.playing = numOr(g, "playing", 0);
    // Votes are a separate call; absent or malformed leaves the counts at zero.
    const auto v = parseUntrusted(votes);
    if (!v.is_discarded() && v.is_object() && v.contains("data") && v["data"].is_array() && !v["data"].empty()) {
        const auto &vv = v["data"][0];
        out.up = numOr(vv, "upVotes", 0);
        out.down = numOr(vv, "downVotes", 0);
    }
    return true;
}

bool parseUser(const std::string &text, UserInfo &out) {
    const auto j = parseUntrusted(text);
    if (j.is_discarded() || !j.is_object() || !j.contains("id")) return false;
    out.userId = idStr(j["id"]);
    out.name = strOr(j, "name");
    out.displayName = strOr(j, "displayName");
    return !out.userId.empty() && !out.name.empty();
}

bool parseUserByUsername(const std::string &text, UserInfo &out) {
    const auto j = parseUntrusted(text);
    if (j.is_discarded() || !j.is_object() || !j.contains("data") || !j["data"].is_array() || j["data"].empty())
        return false;
    const auto &u = j["data"][0];
    if (!u.contains("id")) return false;
    out.userId = idStr(u["id"]);
    out.name = strOr(u, "name");
    out.displayName = strOr(u, "displayName");
    return !out.userId.empty() && !out.name.empty();
}

bool parsePresence(const std::string &text, std::vector<FriendPresence> &out) {
    const auto j = parseUntrusted(text);
    if (j.is_discarded() || !j.is_object() || !j.contains("userPresences") || !j["userPresences"].is_array())
        return false;
    for (const auto &p : j["userPresences"]) {
        FriendPresence fp;
        if (p.contains("userId")) fp.userId = idStr(p["userId"]);
        fp.presenceType = static_cast<int>(numOr(p, "userPresenceType", 0));
        fp.lastLocation = strOr(p, "lastLocation");
        if (p.contains("placeId") && !p["placeId"].is_null()) fp.placeId = idStr(p["placeId"]);
        if (p.contains("universeId") && !p["universeId"].is_null()) fp.universeId = idStr(p["universeId"]);
        out.push_back(fp);
    }
    return true;
}

bool parseFriends(const std::string &text, std::vector<UserInfo> &out) {
    const auto j = parseUntrusted(text);
    if (j.is_discarded() || !j.is_object() || !j.contains("data") || !j["data"].is_array()) return false;
    for (const auto &u : j["data"]) {
        if (!u.contains("id")) continue;
        UserInfo ui;
        ui.userId = idStr(u["id"]);
        ui.name = strOr(u, "name");
        ui.displayName = strOr(u, "displayName");
        if (!ui.userId.empty() && !ui.name.empty()) out.push_back(ui);
    }
    return true;
}

bool lookupGame(const Fetcher &fetch, const std::string &cookie, const std::string &placeId, GameInfo &out,
                std::string &error) {
    Response uni;
    if (!call(fetch, "GET", "https://apis.roblox.com/universes/v1/places/" + placeId + "/universe", cookie, "", uni)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (!statusOk(uni.status, error)) return false;
    std::string universeId;
    if (!parseUniverseId(uni.body, universeId)) {
        error = "No game found with that id.";
        return false;
    }
    Response details;
    if (!call(fetch, "GET", "https://games.roblox.com/v1/games?universeIds=" + universeId, cookie, "", details)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (!statusOk(details.status, error)) return false;
    Response votes;
    call(fetch, "GET", "https://games.roblox.com/v1/games/votes?universeIds=" + universeId, cookie, "", votes);
    if (!parseGameInfo(details.body, votes.body, out)) {
        error = "Couldn't read that game's details.";
        return false;
    }
    out.universeId = universeId;
    out.placeId = placeId;
    return true;
}

bool lookupUserById(const Fetcher &fetch, const std::string &userId, UserInfo &out, std::string &error) {
    Response r;
    if (!call(fetch, "GET", "https://users.roblox.com/v1/users/" + userId, "", "", r)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (!statusOk(r.status, error)) return false;
    if (!parseUser(r.body, out)) {
        error = "No user found with that id.";
        return false;
    }
    return true;
}

bool lookupUserByName(const Fetcher &fetch, const std::string &username, UserInfo &out, std::string &error) {
    const std::string body = "{\"usernames\":[\"" + username + "\"],\"excludeBannedUsers\":false}";
    Response r;
    if (!call(fetch, "POST", "https://users.roblox.com/v1/usernames/users", "", body, r)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (!statusOk(r.status, error)) return false;
    if (!parseUserByUsername(r.body, out)) {
        error = "No user found with that name.";
        return false;
    }
    return true;
}

bool castVote(const Fetcher &fetch, const std::string &cookie, const std::string &universeId, bool like,
              std::string &error) {
    const std::string url = "https://games.roblox.com/v1/games/" + universeId + "/user-votes";
    const std::string body = like ? "{\"vote\":true}" : "{\"vote\":false}";
    Response resp;
    if (!authedWrite(fetch, "PATCH", url, cookie, body, resp)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (resp.status == 401 || resp.status == 403) {
        error = "Sign in to Roblox in Sober to vote.";
        return false;
    }
    return statusOk(resp.status, error);
}

bool myFriendsPresence(const Fetcher &fetch, const std::string &cookie, std::vector<FriendPresence> &out,
                       std::string &error) {
    Response me;
    if (!call(fetch, "GET", "https://users.roblox.com/v1/users/authenticated", cookie, "", me)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (me.status == 401 || me.status == 403) {
        error = "Sign in to Roblox in Sober to see friends.";
        return false;
    }
    if (!statusOk(me.status, error)) return false;
    UserInfo self;
    if (!parseUser(me.body, self)) {
        error = "Couldn't read your Roblox account.";
        return false;
    }
    Response friendsResp;
    if (!call(fetch, "GET", "https://friends.roblox.com/v1/users/" + self.userId + "/friends", cookie, "", friendsResp)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (!statusOk(friendsResp.status, error)) return false;
    std::vector<UserInfo> friends;
    if (!parseFriends(friendsResp.body, friends)) {
        error = "Couldn't read your friends list.";
        return false;
    }
    if (friends.empty()) return true; // no friends, no presence — not an error
    std::string ids;
    for (const auto &f : friends) ids += (ids.empty() ? "" : ",") + f.userId;
    const std::string body = "{\"userIds\":[" + ids + "]}";
    Response presence;
    if (!authedWrite(fetch, "POST", "https://presence.roblox.com/v1/presence/users", cookie, body, presence)) {
        error = "Couldn't reach Roblox.";
        return false;
    }
    if (presence.status == 401 || presence.status == 403) {
        error = "Sign in to Roblox in Sober to see friends.";
        return false;
    }
    if (!statusOk(presence.status, error)) return false;
    std::vector<FriendPresence> raw;
    if (!parsePresence(presence.body, raw)) {
        error = "Couldn't read friends' activity.";
        return false;
    }
    // Join each presence to the friend's name.
    for (auto &p : raw) {
        for (const auto &f : friends)
            if (f.userId == p.userId) {
                p.name = f.displayName.empty() ? f.name : f.displayName;
                break;
            }
        out.push_back(p);
    }
    return true;
}

Query classifyQuery(const std::string &text, bool userMode) {
    const size_t a = text.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return Query::Invalid;
    const size_t b = text.find_last_not_of(" \t\r\n");
    const std::string t = text.substr(a, b - a + 1);
    if (t.empty() || t.size() > 20) return Query::Invalid;
    bool allDigits = true;
    for (char c : t)
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            allDigits = false;
            break;
        }
    if (allDigits) return userMode ? Query::UserId : Query::GameId;
    if (!userMode) return Query::Invalid; // games are searched by id only
    // A username: 3-20 chars of letters, digits or underscores. A string that
    // slips through just yields one failed lookup and a clean "not found".
    if (t.size() < 3) return Query::Invalid;
    for (char c : t)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return Query::Invalid;
    return Query::Username;
}

} // namespace roblox
