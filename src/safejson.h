// JSON from strangers: anything nested absurdly deep is refused, because
// writing it out again would overflow the stack.
#pragma once

#include "json.hpp"

inline nlohmann::json parseUntrusted(const std::string &text) {
    int depth = 0;
    bool quoted = false;
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (quoted) {
            if (c == '\\') ++i;
            else if (c == '"') quoted = false;
        } else if (c == '"') quoted = true;
        else if ((c == '{' || c == '[') && ++depth > 64) return nlohmann::json(nlohmann::json::value_t::discarded);
        else if (c == '}' || c == ']') --depth;
    }
    return nlohmann::json::parse(text, nullptr, false);
}
