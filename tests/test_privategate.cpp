#include "tests.h"
#include "../src/sha256.h"
#include "../src/privategate.h"

void testPrivateGate() {
    // SHA-256 matches the published test vectors.
    CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256Hex("The quick brown fox jumps over the lazy dog") ==
          "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");

    // Keys ignore spacing and case, and only the right ones unlock.
    CHECK(canonicalKey("  chablis-ab cd ef ") == "CHABLIS-ABCDEF");
    std::string good = sha256Hex(canonicalKey("my-secret-key"));
    std::vector<std::string> valid = {good, "DEADBEEF"};
    CHECK(keyUnlocks("my-secret-key", valid));
    CHECK(keyUnlocks("  MY-secret-KEY ", valid));  // spacing + case don't matter
    CHECK(!keyUnlocks("wrong-key", valid));
    CHECK(!keyUnlocks("my-secret-key", {}));  // no keys: nothing unlocks

    // A normal (public) build carries no keys and is never a private build.
#ifndef CHABLIS_PRIVATE
    CHECK(!privateBuild());
    CHECK(privateKeyHashes().empty());
#endif

    // Unlock persists under paths.data; the wrong key is refused; lock forgets it.
    TempDir tmp;
    Paths p = findPaths(tmp.path());
    std::string err;
    CHECK(!privateUnlockedWith(p, valid));  // starts locked
    CHECK(!unlockPrivateWith(p, "nope", valid, err) && !err.empty());
    CHECK(!privateUnlockedWith(p, valid));  // still locked
    CHECK(unlockPrivateWith(p, "my-secret-key", valid, err));  // right key
    CHECK(privateUnlockedWith(p, valid));  // unlocked, and it persisted
    lockPrivate(p);
    CHECK(!privateUnlockedWith(p, valid));  // locked again
}
