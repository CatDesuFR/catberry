// base64url without padding.
#pragma once
#include <string>
std::string toBase64(const std::string &bytes);
bool fromBase64(const std::string &text, std::string &bytes);
