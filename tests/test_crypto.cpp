// ChaCha20 against the RFC 8439 test vectors, and the key-derived vault that
// seals the private build's licensed content so the binary alone can't yield it.
#include "test.h"
#include "../src/chacha20.h"
#include "../src/pbkdf2.h"
#include "../src/privatevault.h"

#include <string>

namespace {
std::string unhex(const std::string &h) {
    std::string out;
    for (size_t i = 0; i + 1 < h.size(); i += 2)
        out.push_back(static_cast<char>(std::stoi(h.substr(i, 2), nullptr, 16)));
    return out;
}
std::string hex(const std::string &s) {
    static const char *d = "0123456789abcdef";
    std::string o;
    for (unsigned char c : s) {
        o.push_back(d[c >> 4]);
        o.push_back(d[c & 0xf]);
    }
    return o;
}
const std::string kKey = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
} // namespace

void testCrypto() {
    std::string key = unhex(kKey);

    // RFC 8439 §2.3.2: the block function keystream at counter 1.
    std::string ks = chacha20(key, unhex("000000090000004a00000000"), 1, std::string(64, '\0'));
    CHECK(hex(ks) ==
          "10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c733c068030422aa9ac3d46c4e"
          "d2826446079faa0914c2d705d98b02a2b5129cd1de164eb9cbd083e8a2503c4e");

    // RFC 8439 §2.4.2: encrypting the sample text at counter 1.
    std::string nonce = unhex("000000000000004a00000000");
    std::string pt = "Ladies and Gentlemen of the class of '99: If I could offer you only one "
                     "tip for the future, sunscreen would be it.";
    std::string ct = chacha20(key, nonce, 1, pt);
    CHECK(hex(ct) ==
          "6e2e359a2568f98041ba0728dd0d6981e97e7aec1d4360c20a27afccfd9fae0b"
          "f91b65c5524733ab8f593dabcd62b3571639d624e65152ab8f530c359f0861d8"
          "07ca0dbf500d6a6156a38e088a22b65e52bc514d16ccf806818ce91ab7793736"
          "5af90bbf74a35be6b40b8eedf2785e42874d");
    // Encrypt and decrypt are the same operation.
    CHECK(chacha20(key, nonce, 1, ct) == pt);

    // ---- key-derived vault ----
    const std::string skyFile = "\x89PNG\r\n\x1a\n...pretend this is a licensed skybox...";
    std::string right = "CHABLIS-RUZDK-HBMX4-GDN3P";
    std::string wrong = "CHABLIS-0000-0000-0000";

    std::string sealed = vaultSeal(skyFile, right);
    CHECK(sealed != skyFile);                 // the plaintext isn't sitting in the output
    CHECK(sealed.find(skyFile) == std::string::npos);

    std::string opened;
    CHECK(vaultOpen(sealed, right, opened));   // the right key recovers it
    CHECK(opened == skyFile);

    std::string dud;
    CHECK(!vaultOpen(sealed, wrong, dud));      // the wrong key does not
    // Canonicalisation carries over: spacing and letter case don't matter.
    std::string loose;
    CHECK(vaultOpen(sealed, "  chablis-ruzdk-hbmx4-gdn3p  ", loose));
    CHECK(loose == skyFile);

    // ---- PBKDF2-HMAC-SHA256 (RFC 7914 §11) ----
    CHECK(hex(pbkdf2Sha256("passwd", "salt", 1, 64)) ==
          "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"
          "49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783");
    CHECK(hex(pbkdf2Sha256("Password", "NaCl", 80000, 64)) ==
          "4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56"
          "a1d425a1225833549adb841b51c9b3176a272bdebba1d078478f62b397f33c8d");
}
