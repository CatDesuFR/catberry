// HMAC-SHA256 (RFC 2104) and PBKDF2-HMAC-SHA256 (RFC 8018), used to hash local
// account passwords with a salt and many rounds. Checked against the RFC 7914
// §11 test vectors. A password is never stored — only its PBKDF2 output.
#pragma once

#include <cstdint>
#include <string>

std::string hmacSha256(const std::string &key, const std::string &message);

// Derives dkLen bytes from password + salt with `iterations` rounds.
std::string pbkdf2Sha256(const std::string &password, const std::string &salt, std::uint32_t iterations, std::size_t dkLen);
