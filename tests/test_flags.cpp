#include "tests.h"
#include "../src/flags.h"

#include <algorithm>
#include <set>

void testFlagSettings() {
    std::string err;
    std::set<std::string> seen;
    for (auto &s : flagSettings()) {
        CHECK(s.options.size() >= 2 && s.options[0].flags.empty());  // the first one is always Roblox's own choice
        CHECK(!s.names.empty());
        for (auto &n : s.names) CHECK(seen.insert(n).second && flagState(n) == FlagState::Works);
        for (size_t i = 0; i < s.options.size(); i++) {
            for (auto &[n, v] : s.options[i].flags) CHECK(checkFlag(n, v, err) && std::count(s.names.begin(), s.names.end(), n) == 1);
            // Choosing shows as chosen, and leaves other flags alone.
            Flags f{{"FStringMine", "x"}};
            choose(s, s.options.size() - 1, f);
            choose(s, i, f);
            CHECK(chosen(s, f) == int(i) && f.at("FStringMine") == "x" && f.size() == 1 + s.options[i].flags.size());
        }
    }
    // Values no option has are neither hidden nor changed.
    for (auto &s : flagSettings())
        if (s.names[0] == "FIntDebugForceMSAASamples") CHECK(chosen(s, {{"FIntDebugForceMSAASamples", "3"}}) == -1);
    // Every preset can be shown with these.
    for (auto &p : presets())
        for (auto &s : flagSettings()) CHECK(chosen(s, p.flags) >= 0);
}
