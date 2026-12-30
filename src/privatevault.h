// The private build's licensed content (skies and extras) is sealed with a key
// derived from the access key the keyholder types. The binary carries only the
// sealed bytes — never the content, never the key — so taking the binary apart
// yields ciphertext, not the skies. The access key is canonicalised inside, so
// spacing and letter case don't matter.
#pragma once

#include <string>

// Returns `plaintext` sealed under `accessKey` (a fresh random nonce each time,
// stored with the output). Encrypt-only; anyone with a valid key can re-open it.
std::string vaultSeal(const std::string &plaintext, const std::string &accessKey);

// Recovers what vaultSeal stored. Returns false (and leaves `out` untouched)
// when the key is wrong or the sealed bytes are corrupt.
bool vaultOpen(const std::string &sealed, const std::string &accessKey, std::string &out);
