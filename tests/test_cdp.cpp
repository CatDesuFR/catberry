#include "../src/cdp.h"
#include "test.h"

#include <fstream>
#include <sstream>

namespace {
std::string bytes(std::initializer_list<int> b) {
    std::string s;
    for (int c : b) s += static_cast<char>(c);
    return s;
}
} // namespace

void testCdp() {
    // Client frames: FIN + text, masked, payload XORed with the mask.
    CHECK(wsEncodeText("hi", 0x01020304) == bytes({0x81, 0x82, 0x01, 0x02, 0x03, 0x04, 'h' ^ 1, 'i' ^ 2}));
    std::string big = wsEncodeText(std::string(300, 'x'), 0);
    CHECK(big.size() == 2 + 2 + 4 + 300 && (unsigned char)big[1] == (0x80 | 126) && (unsigned char)big[2] == 1 &&
          (unsigned char)big[3] == 44);
    std::string huge = wsEncodeText(std::string(70000, 'x'), 0);
    CHECK((unsigned char)huge[1] == (0x80 | 127) && huge.size() == 2 + 8 + 4 + 70000);

    // Server frames: unmasked.
    auto f = wsDecode(bytes({0x81, 0x05, 'h', 'e', 'l', 'l', 'o'}) + "extra");
    CHECK(f && f->opcode == 1 && f->payload == "hello" && f->consumed == 7);
    CHECK(!wsDecode(bytes({0x81, 0x05, 'h'})));
    std::string medium = bytes({0x81, 126, 1, 44}) + std::string(300, 'y');
    f = wsDecode(medium);
    CHECK(f && f->payload.size() == 300 && f->consumed == medium.size());

    // Picking Spotify's page out of /json/list.
    std::ifstream in("data/json-list.json");
    std::stringstream ss;
    ss << in.rdbuf();
    auto list = nlohmann::json::parse(ss.str());
    CHECK(pickPageTarget(list) == std::optional<std::string>("ws://127.0.0.1:9229/devtools/page/8F1C2A"));
    auto worker = nlohmann::json::parse(R"([{"type":"service_worker","url":"https://xpui.app.spotify.com/sw.js","webSocketDebuggerUrl":"ws://x"}])");
    CHECK(!pickPageTarget(worker));
    auto other = nlohmann::json::parse(R"([{"type":"page","url":"https://example.com/","webSocketDebuggerUrl":"ws://x"}])");
    CHECK(!pickPageTarget(other));
}
