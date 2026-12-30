#include "tests.h"
#include "../src/accounts.h"
#include "../src/cli.h"

#include <sstream>

void testAccounts() {
    TempDir tmp;
    Paths p = findPaths(tmp.path());
    std::string e;

    // Register, then the same name can't be taken twice.
    CHECK(registerAccount(p, "alice", "hunter2", e));
    CHECK(!registerAccount(p, "alice", "other", e) && !e.empty());

    // Right password verifies; wrong, mis-cased, and unknown users don't.
    CHECK(verifyAccount(p, "alice", "hunter2"));
    CHECK(!verifyAccount(p, "alice", "Hunter2"));  // passwords are case-sensitive
    CHECK(!verifyAccount(p, "alice", "wrong"));
    CHECK(!verifyAccount(p, "bob", "hunter2"));     // no such user

    // Bad usernames and empty passwords are refused.
    CHECK(!registerAccount(p, "", "pw", e));
    CHECK(!registerAccount(p, "has space", "pw", e));
    CHECK(!registerAccount(p, "has:colon", "pw", e));
    CHECK(!registerAccount(p, "bob", "", e));        // empty password

    // A second account coexists, and both survive a fresh read of the same dir.
    CHECK(registerAccount(p, "bob", "swordfish", e));
    Paths p2 = findPaths(tmp.path());
    CHECK(verifyAccount(p2, "alice", "hunter2"));
    CHECK(verifyAccount(p2, "bob", "swordfish"));

    // The password itself is never written; the store keeps only hashes.
    CHECK(registerAccount(p, "carol", "hunter2", e));  // same password as alice
    std::string store = slurp(p.data / "accounts");
    CHECK(store.find("alice") != std::string::npos);
    CHECK(store.find("hunter2") == std::string::npos);
    CHECK(verifyAccount(p, "carol", "hunter2"));       // per-user salt, still works

    // login remembers the signed-in user; a bad password doesn't; logout forgets.
    CHECK(currentUser(p).empty());
    CHECK(loginAccount(p, "alice", "hunter2", e));
    CHECK(currentUser(p) == "alice");
    CHECK(!loginAccount(p, "alice", "nope", e) && !e.empty());
    logout(p);
    CHECK(currentUser(p).empty());

    // The CLI commands round-trip through runCommand. Input isn't a terminal
    // here, so readSecret just reads the password lines from the stream.
    auto noWindow = []() { return 0; };
    std::istringstream regIn("secretpw\nsecretpw\n");  // password + confirmation
    std::ostringstream out, errs;
    CHECK(runCommand(p, {"register", "dave"}, regIn, out, errs, noWindow) == 0);

    std::istringstream loginIn("secretpw\n");
    std::ostringstream lo, le;
    CHECK(runCommand(p, {"login", "dave"}, loginIn, lo, le, noWindow) == 0);
    CHECK(currentUser(p) == "dave");

    std::istringstream badIn("wrongpw\n");
    std::ostringstream bo, be;
    CHECK(runCommand(p, {"login", "dave"}, badIn, bo, be, noWindow) != 0);

    // A mismatched confirmation refuses to create the account.
    std::istringstream mismatchIn("one\ntwo\n");
    std::ostringstream mo, me;
    CHECK(runCommand(p, {"register", "erin"}, mismatchIn, mo, me, noWindow) != 0);
    CHECK(!verifyAccount(p, "erin", "one"));

    // activate: dave is still signed in; a bad key is refused, and it needs the
    // right number of arguments and a signed-in account.
    std::istringstream an;
    std::ostringstream ao, ae;
    CHECK(runCommand(p, {"activate"}, an, ao, ae, noWindow) == 2);  // missing KEY
    std::istringstream aw;
    std::ostringstream awo, awe;
    CHECK(runCommand(p, {"activate", "CHABLIS-WRONG-KEY"}, aw, awo, awe, noWindow) == 1 && !awe.str().empty());
    logout(p);
    std::istringstream as;
    std::ostringstream aso, ase;
    CHECK(runCommand(p, {"activate", "CHABLIS-WRONG-KEY"}, as, aso, ase, noWindow) == 1
          && ase.str().find("Sign in") != std::string::npos);
}
