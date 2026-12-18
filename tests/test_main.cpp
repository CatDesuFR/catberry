#include "../src/version.h"
#include "test.h"

void testMain() {
    CHECK(versionString() == SPOTIFYAO_VERSION);
    CHECK(!versionString().empty());
}
