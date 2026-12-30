// ChaCha20 stream cipher (RFC 8439). Encrypting and decrypting are the same XOR
// of the data with the keystream, so one function does both.
#pragma once

#include <cstdint>
#include <string>

// key must be 32 bytes and nonce 12 bytes; returns `data` XORed with the
// keystream from block `counter` onward (same length as `data`). An empty
// string is returned when the key or nonce size is wrong.
std::string chacha20(const std::string &key, const std::string &nonce, std::uint32_t counter, const std::string &data);
