#include "tests.h"

#include "../src/roblox_api.h"

namespace {
// A scripted Fetcher: returns canned responses in order and records requests.
struct StubFetcher {
    std::vector<roblox::Response> responses;
    std::vector<roblox::Request> seen;
    size_t calls = 0;
    bool ran = true;
    roblox::Fetcher fn() {
        return [this](const roblox::Request &req, roblox::Response &resp) {
            seen.push_back(req);
            if (calls < responses.size()) resp = responses[calls];
            else resp = roblox::Response{};
            ++calls;
            return ran;
        };
    }
};
} // namespace

void testRobloxApi() {
    using namespace roblox;

    // --- parsers ---
    {
        std::string u;
        CHECK(parseUniverseId("{\"universeId\":9876}", u) && u == "9876");
        CHECK(!parseUniverseId("{\"x\":1}", u));
        CHECK(!parseUniverseId("not json", u));
    }
    {
        GameInfo g;
        CHECK(parseGameInfo(
            "{\"data\":[{\"id\":9876,\"rootPlaceId\":1234,\"name\":\"Arena\",\"creator\":{\"name\":\"Dev\"},\"playing\":42}]}",
            "{\"data\":[{\"id\":9876,\"upVotes\":100,\"downVotes\":5}]}", g));
        CHECK(g.name == "Arena" && g.universeId == "9876" && g.placeId == "1234" && g.creator == "Dev" &&
              g.playing == 42 && g.up == 100 && g.down == 5);
        GameInfo e;
        CHECK(!parseGameInfo("{\"data\":[]}", "", e));
    }
    {
        UserInfo u;
        CHECK(parseUser("{\"id\":261,\"name\":\"builderman\",\"displayName\":\"Builderman\"}", u));
        CHECK(u.userId == "261" && u.name == "builderman" && u.displayName == "Builderman");
        UserInfo e;
        CHECK(!parseUser("{\"name\":\"x\"}", e));
    }
    {
        UserInfo u;
        CHECK(parseUserByUsername("{\"data\":[{\"id\":261,\"name\":\"builderman\",\"displayName\":\"Builderman\"}]}", u) &&
              u.userId == "261");
        UserInfo e;
        CHECK(!parseUserByUsername("{\"data\":[]}", e));
    }
    {
        std::vector<FriendPresence> p;
        CHECK(parsePresence(
            "{\"userPresences\":[{\"userPresenceType\":2,\"lastLocation\":\"Arena\",\"placeId\":1234,\"universeId\":9876,\"userId\":261}]}",
            p));
        CHECK(p.size() == 1 && p[0].userId == "261" && p[0].presenceType == 2 && p[0].placeId == "1234" &&
              p[0].universeId == "9876");
    }
    {
        std::vector<UserInfo> f;
        CHECK(parseFriends("{\"data\":[{\"id\":261,\"name\":\"builderman\"}]}", f) && f.size() == 1 && f[0].userId == "261");
    }

    // --- classifyQuery ---
    CHECK(classifyQuery("1234", false) == Query::GameId);
    CHECK(classifyQuery("1234", true) == Query::UserId);
    CHECK(classifyQuery("Builderman", true) == Query::Username);
    CHECK(classifyQuery("Builderman", false) == Query::Invalid);
    CHECK(classifyQuery("", true) == Query::Invalid);

    // --- lookupGame happy path ---
    {
        StubFetcher s;
        s.responses = {{200, "{\"universeId\":9876}", ""},
                       {200, "{\"data\":[{\"id\":9876,\"rootPlaceId\":1234,\"name\":\"Arena\",\"creator\":{\"name\":\"Dev\"},\"playing\":42}]}", ""},
                       {200, "{\"data\":[{\"id\":9876,\"upVotes\":100,\"downVotes\":5}]}", ""}};
        GameInfo g;
        std::string err;
        CHECK(lookupGame(s.fn(), "", "1234", g, err) && g.name == "Arena" && g.placeId == "1234" && g.up == 100);
    }
    // --- lookupGame rate-limited → one attempt, error ---
    {
        StubFetcher s;
        s.responses = {{429, "", ""}};
        GameInfo g;
        std::string err;
        CHECK(!lookupGame(s.fn(), "", "1234", g, err) && !err.empty() && s.calls == 1);
    }

    // --- castVote CSRF handshake: 403+token, retry with it, 200 ---
    {
        StubFetcher s;
        s.responses = {{403, "", "T"}, {200, "", ""}};
        std::string err;
        CHECK(castVote(s.fn(), "ck", "9876", true, err));
        CHECK(s.calls == 2 && s.seen[0].csrfToken == "" && s.seen[1].csrfToken == "T");
    }
    // --- castVote 403 without a token → no retry, fail ---
    {
        StubFetcher s;
        s.responses = {{403, "", ""}};
        std::string err;
        CHECK(!castVote(s.fn(), "ck", "9876", true, err) && s.calls == 1);
    }
    // --- castVote still 403 after the single retry → fail, exactly one retry ---
    {
        StubFetcher s;
        s.responses = {{403, "", "T"}, {403, "", "T"}};
        std::string err;
        CHECK(!castVote(s.fn(), "ck", "9876", true, err) && s.calls == 2);
    }

    // --- myFriendsPresence: the authenticated presence POST does the CSRF
    //     handshake (403+token → retry once), so friends still resolve ---
    {
        StubFetcher s;
        s.responses = {
            {200, "{\"id\":5,\"name\":\"me\"}", ""},                                   // authenticated
            {200, "{\"data\":[{\"id\":9,\"name\":\"pal\"}]}", ""},                      // friends
            {403, "", "T"},                                                            // presence needs CSRF
            {200, "{\"userPresences\":[{\"userPresenceType\":2,\"placeId\":77,\"universeId\":88,\"userId\":9}]}", ""}};
        std::vector<FriendPresence> fr;
        std::string err;
        CHECK(myFriendsPresence(s.fn(), "ck", fr, err));
        CHECK(s.calls == 4 && fr.size() == 1 && fr[0].placeId == "77" && fr[0].name == "pal");
    }

    // --- the cookie never appears in a URL (only in Request.cookie) ---
    {
        StubFetcher s;
        s.responses = {{200, "{\"universeId\":9876}", ""},
                       {200, "{\"data\":[{\"id\":9876,\"rootPlaceId\":1234,\"name\":\"Arena\"}]}", ""},
                       {200, "{\"data\":[{\"id\":9876,\"upVotes\":1,\"downVotes\":0}]}", ""}};
        GameInfo g;
        std::string err;
        lookupGame(s.fn(), "SECRETCOOKIE", "1234", g, err);
        for (const auto &req : s.seen) {
            CHECK(req.url.find("SECRETCOOKIE") == std::string::npos);
            CHECK(req.cookie == "SECRETCOOKIE");
        }
    }
}
