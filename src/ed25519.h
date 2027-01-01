// Ed25519 signatures (RFC 8032): keys are signed on the developer's PC and
// checked everywhere else with the public key. All values are raw bytes.
#pragma once

#include <string>

std::string ed25519PublicKey(const std::string &seed); // 32 bytes from a 32 byte seed
std::string ed25519Sign(const std::string &seed, const std::string &message); // 64 bytes
bool ed25519Verify(const std::string &publicKey, const std::string &message, const std::string &signature);
