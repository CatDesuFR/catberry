#include "tests.h"

void testFetchAuthed() {
    // parseResponseHeader: case-insensitive, trims CR, reports absent as empty.
    {
        const std::string dump =
            "HTTP/1.1 403 Forbidden\r\nX-CSRF-TOKEN: ABC123\r\nContent-Type: application/json\r\n\r\n";
        CHECK(parseResponseHeader(dump, "x-csrf-token") == "ABC123");
        CHECK(parseResponseHeader(dump, "content-type") == "application/json");
        CHECK(parseResponseHeader(dump, "missing").empty());
    }
    // Two header blocks (redirect then final): the last occurrence wins.
    {
        const std::string dump =
            "HTTP/1.1 302 Found\r\nx-csrf-token: OLD\r\n\r\nHTTP/1.1 200 OK\r\nx-csrf-token: NEW\r\n\r\n";
        CHECK(parseResponseHeader(dump, "X-CSRF-Token") == "NEW");
    }
    // authedRequest over file:// returns the file's body (status 0 for file://).
    {
        TempDir tmp;
        const fs::path file = fs::path(tmp.path()) / "payload.json";
        CHECK(writeFile(file, "{\"ok\":true}"));
        HttpResult r;
        const bool ran = authedRequest("GET", "file://" + file.string(), "", "", "", r);
        CHECK(ran);
        CHECK(r.body == "{\"ok\":true}");
    }
}
