// SHA-256 of a byte string, as lowercase hex. Used to check private keys
// without keeping the keys themselves in the binary.
#pragma once

#include <string>

std::string sha256Hex(const std::string &data);
// The raw 32-byte digest (not hex). Used to build HMAC-SHA256.
std::string sha256Raw(const std::string &data);
