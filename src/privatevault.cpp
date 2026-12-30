#include "privatevault.h"

#include "chacha20.h"
#include "privategate.h"
#include "sha256.h"

#include <fstream>
#include <random>

namespace {
// 8-byte marker placed inside the encrypted region. After decrypting, a correct
// key reproduces it; a wrong key leaves garbage, so this tells the two apart.
const std::string kMagic = "CHBVLT1\n";

std::string unhex(const std::string &h) {
    auto v = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    std::string out;
    out.reserve(h.size() / 2);
    for (std::size_t i = 0; i + 1 < h.size(); i += 2)
        out.push_back(static_cast<char>((v(h[i]) << 4) | v(h[i + 1])));
    return out;
}

// The 32-byte ChaCha key derived from the access key. Domain-separated from the
// verifier hash stored to unlock the build, so that hash can't yield this key.
std::string contentKey(const std::string &accessKey) {
    return unhex(sha256Hex("chablis-vault-key\x01" + canonicalKey(accessKey)));
}

std::string randomNonce() {
    std::string n(12, '\0');
    std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (urandom && urandom.read(&n[0], 12)) return n;
    std::random_device rd;
    for (char &b : n) b = static_cast<char>(rd() & 0xff);
    return n;
}
} // namespace

std::string vaultSeal(const std::string &plaintext, const std::string &accessKey) {
    std::string nonce = randomNonce();
    std::string body = chacha20(contentKey(accessKey), nonce, 1, kMagic + plaintext);
    return nonce + body;
}

bool vaultOpen(const std::string &sealed, const std::string &accessKey, std::string &out) {
    if (sealed.size() < 12 + kMagic.size()) return false;
    std::string nonce = sealed.substr(0, 12);
    std::string plain = chacha20(contentKey(accessKey), nonce, 1, sealed.substr(12));
    if (plain.compare(0, kMagic.size(), kMagic) != 0) return false;
    out = plain.substr(kMagic.size());
    return true;
}
