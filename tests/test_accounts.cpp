#include "../src/accounts.h"
#include "../src/ed25519.h"
#include "../src/fetch.h"
#include "../src/keys.h"
#include "test.h"

#include <filesystem>

namespace {
std::string hex(const std::string &h) {
    std::string o;
    for (size_t i = 0; i + 1 < h.size(); i += 2) o.push_back(char(std::stoi(h.substr(i, 2), nullptr, 16)));
    return o;
}
} // namespace

void testAccounts() {
    // RFC 8032, 7.1: tests 1 to 3.
    const char *vectors[3][4] = {
        {"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
         "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"},
        {"4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
         "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"},
        {"c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7", "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
         "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"}};
    for (auto &v : vectors) {
        CHECK(ed25519PublicKey(hex(v[0])) == hex(v[1]));
        CHECK(ed25519Sign(hex(v[0]), hex(v[2])) == hex(v[3]));
        CHECK(ed25519Verify(hex(v[1]), hex(v[2]), hex(v[3])));
        CHECK(!ed25519Verify(hex(v[1]), hex(v[2]) + "x", hex(v[3])));
        std::string bad = hex(v[3]);
        bad[40] = char(bad[40] ^ 1);
        CHECK(!ed25519Verify(hex(v[1]), hex(v[2]), bad));
    }

    std::string raw;
    CHECK(fromBase32(base32("hello \xff\x01"), raw) && raw == "hello \xff\x01");
    CHECK(!fromBase32("AB!", raw));

    TempDir one, two;
    const std::filesystem::path here = one.path(), there = two.path();
    std::string e;
    CHECK(!registerAccount(here, "", "pw", e) && !registerAccount(here, "a:b", "pw", e) && !registerAccount(here, "..", "pw", e));
    CHECK(!registerAccount(here, "alex", "", e));
    CHECK(registerAccount(here, "alex", "secret", e));
    CHECK(!registerAccount(here, "alex", "other", e));
    CHECK(currentUser(here).empty());
    CHECK(!loginAccount(here, "alex", "wrong", e) && currentUser(here).empty());
    CHECK(loginAccount(here, "alex", "secret", e) && currentUser(here) == "alex");
    readSmallFile(here / "accounts", raw);
    CHECK(raw.find("secret") == std::string::npos);

    // The same name on another PC is another account.
    CHECK(registerAccount(there, "alex", "secret", e) && loginAccount(there, "alex", "secret", e));
    const std::string id = accountId(here, "alex");
    CHECK(validId(id) && id != accountId(there, "alex") && id == accountId(here, "alex"));
    CHECK(!validId("alex") && !validId("#7F3K9QWX") && !validId("alex#7F3") && !validId("a b#7F3K9QWX"));

    const std::string seed(32, 'k'), pub = ed25519PublicKey(seed), key = makeKey(seed, "olive", id);
    std::string tool;
    CHECK(key.rfind("OLIVE-", 0) == 0);
    CHECK(!activatedWith(pub, here, "olive"));
    CHECK(!activateWith(pub, there, key, tool, e)); // not theirs
    CHECK(!activateWith(pub, here, "CHABLIS" + key.substr(5), tool, e)); // not for that tool
    CHECK(!activateWith(pub, here, key.substr(0, 50), tool, e) && !activateWith(pub, here, "", tool, e));
    CHECK(!activateWith(ed25519PublicKey(std::string(32, 'x')), here, key, tool, e)); // not signed by the developer
    CHECK(activateWith(pub, here, " " + key.substr(0, 20) + "\n" + key.substr(20), tool, e) && tool == "olive");
    CHECK(activatedWith(pub, here, "olive") && !activatedWith(pub, here, "chablis"));
    std::filesystem::copy_file(here / "keys", there / "keys");
    CHECK(!activatedWith(pub, there, "olive")); // a copied key file opens nothing
    logoutAccount(here);
    CHECK(currentUser(here).empty() && !activatedWith(pub, here, "olive"));
    CHECK(!activateWith(pub, here, key, tool, e) && e.find("Log in") != std::string::npos);
    CHECK(developerName("CatDesu") && developerName("catdesu") && !developerName("catdesu2"));
    CHECK(needsKey("olive") && needsKey("chablis") && !needsKey("ac"));
}
