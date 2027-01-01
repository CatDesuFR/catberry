#include "ed25519.h"

#include <cstdint>

// The curve arithmetic follows TweetNaCl (public domain, D. J. Bernstein and others).
namespace {
using u8 = unsigned char;
using u64 = std::uint64_t;
using i64 = std::int64_t;

const u64 K[80] = {
    0x428a2f98d728ae22ull, 0x7137449123ef65cdull, 0xb5c0fbcfec4d3b2full, 0xe9b5dba58189dbbcull,
    0x3956c25bf348b538ull, 0x59f111f1b605d019ull, 0x923f82a4af194f9bull, 0xab1c5ed5da6d8118ull,
    0xd807aa98a3030242ull, 0x12835b0145706fbeull, 0x243185be4ee4b28cull, 0x550c7dc3d5ffb4e2ull,
    0x72be5d74f27b896full, 0x80deb1fe3b1696b1ull, 0x9bdc06a725c71235ull, 0xc19bf174cf692694ull,
    0xe49b69c19ef14ad2ull, 0xefbe4786384f25e3ull, 0x0fc19dc68b8cd5b5ull, 0x240ca1cc77ac9c65ull,
    0x2de92c6f592b0275ull, 0x4a7484aa6ea6e483ull, 0x5cb0a9dcbd41fbd4ull, 0x76f988da831153b5ull,
    0x983e5152ee66dfabull, 0xa831c66d2db43210ull, 0xb00327c898fb213full, 0xbf597fc7beef0ee4ull,
    0xc6e00bf33da88fc2ull, 0xd5a79147930aa725ull, 0x06ca6351e003826full, 0x142929670a0e6e70ull,
    0x27b70a8546d22ffcull, 0x2e1b21385c26c926ull, 0x4d2c6dfc5ac42aedull, 0x53380d139d95b3dfull,
    0x650a73548baf63deull, 0x766a0abb3c77b2a8ull, 0x81c2c92e47edaee6ull, 0x92722c851482353bull,
    0xa2bfe8a14cf10364ull, 0xa81a664bbc423001ull, 0xc24b8b70d0f89791ull, 0xc76c51a30654be30ull,
    0xd192e819d6ef5218ull, 0xd69906245565a910ull, 0xf40e35855771202aull, 0x106aa07032bbd1b8ull,
    0x19a4c116b8d2d0c8ull, 0x1e376c085141ab53ull, 0x2748774cdf8eeb99ull, 0x34b0bcb5e19b48a8ull,
    0x391c0cb3c5c95a63ull, 0x4ed8aa4ae3418acbull, 0x5b9cca4f7763e373ull, 0x682e6ff3d6b2b8a3ull,
    0x748f82ee5defb2fcull, 0x78a5636f43172f60ull, 0x84c87814a1f0ab72ull, 0x8cc702081a6439ecull,
    0x90befffa23631e28ull, 0xa4506cebde82bde9ull, 0xbef9a3f7b2c67915ull, 0xc67178f2e372532bull,
    0xca273eceea26619cull, 0xd186b8c721c0c207ull, 0xeada7dd6cde0eb1eull, 0xf57d4f7fee6ed178ull,
    0x06f067aa72176fbaull, 0x0a637dc5a2c898a6ull, 0x113f9804bef90daeull, 0x1b710b35131c471bull,
    0x28db77f523047d84ull, 0x32caab7b40c72493ull, 0x3c9ebe0a15c9bebcull, 0x431d67c49c100d4cull,
    0x4cc5d4becb3e42b6ull, 0x597f299cfc657e2aull, 0x5fcb6fab3ad6faecull, 0x6c44198c4a475817ull};

u64 rotr(u64 x, int n) { return (x >> n) | (x << (64 - n)); }

std::string sha512(const std::string &data) {
    u64 h[8] = {
    0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull, 0x3c6ef372fe94f82bull, 0xa54ff53a5f1d36f1ull,
    0x510e527fade682d1ull, 0x9b05688c2b3e6c1full, 0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull};
    std::string m = data;
    m.push_back(char(0x80));
    while (m.size() % 128 != 120) m.push_back('\0');
    for (int i = 7; i >= 0; i--) m.push_back(char((u64(data.size()) * 8 >> (i * 8)) & 0xff));
    for (size_t at = 0; at < m.size(); at += 128) {
        u64 w[80];
        for (int i = 0; i < 16; i++) {
            w[i] = 0;
            for (int j = 0; j < 8; j++) w[i] = (w[i] << 8) | u8(m[at + size_t(i * 8 + j)]);
        }
        for (int i = 16; i < 80; i++)
            w[i] = w[i - 16] + (rotr(w[i - 15], 1) ^ rotr(w[i - 15], 8) ^ (w[i - 15] >> 7)) + w[i - 7] +
                   (rotr(w[i - 2], 19) ^ rotr(w[i - 2], 61) ^ (w[i - 2] >> 6));
        u64 v[8];
        for (int i = 0; i < 8; i++) v[i] = h[i];
        for (int i = 0; i < 80; i++) {
            u64 t1 = v[7] + (rotr(v[4], 14) ^ rotr(v[4], 18) ^ rotr(v[4], 41)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
            u64 t2 = (rotr(v[0], 28) ^ rotr(v[0], 34) ^ rotr(v[0], 39)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int j = 7; j > 0; j--) v[j] = v[j - 1];
            v[4] += t1;
            v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    std::string out;
    for (u64 x : h)
        for (int i = 7; i >= 0; i--) out.push_back(char((x >> (i * 8)) & 0xff));
    return out;
}

typedef i64 gf[16];
const gf gf0 = {0}, gf1 = {1};
const gf D = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070, 0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
const gf D2 = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0, 0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
const gf X = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c, 0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
const gf Y = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
const gf I = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43, 0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

void set(gf r, const gf a) { for (int i = 0; i < 16; i++) r[i] = a[i]; }
void carry(gf o) {
    for (int i = 0; i < 16; i++) {
        o[i] += i64(1) << 16;
        i64 c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c * 65536;
    }
}
void sel(gf p, gf q, int b) {
    i64 c = ~(i64(b) - 1);
    for (int i = 0; i < 16; i++) {
        i64 t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}
void pack25519(u8 *o, const gf n) {
    gf m, t;
    set(t, n);
    carry(t);
    carry(t);
    carry(t);
    for (int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = int((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel(t, m, 1 - b);
    }
    for (int i = 0; i < 16; i++) {
        o[2 * i] = u8(t[i] & 0xff);
        o[2 * i + 1] = u8(t[i] >> 8);
    }
}
bool same(const u8 *a, const u8 *b) {
    u8 d = 0;
    for (int i = 0; i < 32; i++) d = u8(d | (a[i] ^ b[i]));
    return d == 0;
}
bool equal(const gf a, const gf b) {
    u8 c[32], d[32];
    pack25519(c, a);
    pack25519(d, b);
    return same(c, d);
}
int parity(const gf a) {
    u8 d[32];
    pack25519(d, a);
    return d[0] & 1;
}
void unpack25519(gf o, const u8 *n) {
    for (int i = 0; i < 16; i++) o[i] = n[2 * i] + (i64(n[2 * i + 1]) << 8);
    o[15] &= 0x7fff;
}
void add(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
void sub(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }
void mul(gf o, const gf a, const gf b) {
    i64 t[31] = {0};
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; i++) o[i] = t[i];
    carry(o);
    carry(o);
}
void invert(gf o, const gf in) {
    gf c;
    set(c, in);
    for (int a = 253; a >= 0; a--) {
        mul(c, c, c);
        if (a != 2 && a != 4) mul(c, c, in);
    }
    set(o, c);
}
void pow2523(gf o, const gf in) {
    gf c;
    set(c, in);
    for (int a = 250; a >= 0; a--) {
        mul(c, c, c);
        if (a != 1) mul(c, c, in);
    }
    set(o, c);
}
void addPoint(gf p[4], gf q[4]) {
    gf a, b, c, d, t, e, f, g, h;
    sub(a, p[1], p[0]);
    sub(t, q[1], q[0]);
    mul(a, a, t);
    add(b, p[0], p[1]);
    add(t, q[0], q[1]);
    mul(b, b, t);
    mul(c, p[3], q[3]);
    mul(c, c, D2);
    mul(d, p[2], q[2]);
    add(d, d, d);
    sub(e, b, a);
    sub(f, d, c);
    add(g, d, c);
    add(h, b, a);
    mul(p[0], e, f);
    mul(p[1], h, g);
    mul(p[2], g, f);
    mul(p[3], e, h);
}
void packPoint(u8 *r, gf p[4]) {
    gf tx, ty, zi;
    invert(zi, p[2]);
    mul(tx, p[0], zi);
    mul(ty, p[1], zi);
    pack25519(r, ty);
    r[31] = u8(r[31] ^ (parity(tx) << 7));
}
void scalarMult(gf p[4], gf q[4], const u8 *s) {
    set(p[0], gf0);
    set(p[1], gf1);
    set(p[2], gf1);
    set(p[3], gf0);
    for (int i = 255; i >= 0; i--) {
        int b = (s[i / 8] >> (i & 7)) & 1;
        for (int k = 0; k < 4; k++) sel(p[k], q[k], b);
        addPoint(q, p);
        addPoint(p, p);
        for (int k = 0; k < 4; k++) sel(p[k], q[k], b);
    }
}
void scalarBase(gf p[4], const u8 *s) {
    gf q[4];
    set(q[0], X);
    set(q[1], Y);
    set(q[2], gf1);
    mul(q[3], X, Y);
    scalarMult(p, q, s);
}

const i64 L[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};
void modL(u8 *r, i64 x[64]) {
    i64 c;
    for (int i = 63; i >= 32; i--) {
        c = 0;
        int j;
        for (j = i - 32; j < i - 12; j++) {
            x[j] += c - 16 * x[i] * L[j - (i - 32)];
            c = (x[j] + 128) >> 8;
            x[j] -= c * 256;
        }
        x[j] += c;
        x[i] = 0;
    }
    c = 0;
    for (int j = 0; j < 32; j++) {
        x[j] += c - (x[31] >> 4) * L[j];
        c = x[j] >> 8;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; j++) x[j] -= c * L[j];
    for (int i = 0; i < 32; i++) {
        x[i + 1] += x[i] >> 8;
        r[i] = u8(x[i] & 255);
    }
}
// A hash as a number below the group's order.
void reduce(u8 out[32], const std::string &hash) {
    i64 x[64];
    for (int i = 0; i < 64; i++) x[i] = u8(hash[size_t(i)]);
    modL(out, x);
}
bool belowL(const u8 *s) {
    for (int i = 31; i >= 0; i--)
        if (s[i] != L[i]) return s[i] < L[i];
    return false;
}
// The point with its sign turned, as checking wants it.
bool unpackNegative(gf r[4], const u8 p[32]) {
    gf t, chk, num, den, den2, den4, den6;
    set(r[2], gf1);
    unpack25519(r[1], p);
    mul(num, r[1], r[1]);
    mul(den, num, D);
    sub(num, num, r[2]);
    add(den, r[2], den);
    mul(den2, den, den);
    mul(den4, den2, den2);
    mul(den6, den4, den2);
    mul(t, den6, num);
    mul(t, t, den);
    pow2523(t, t);
    mul(t, t, num);
    mul(t, t, den);
    mul(t, t, den);
    mul(r[0], t, den);
    mul(chk, r[0], r[0]);
    mul(chk, chk, den);
    if (!equal(chk, num)) mul(r[0], r[0], I);
    mul(chk, r[0], r[0]);
    mul(chk, chk, den);
    if (!equal(chk, num)) return false;
    if (parity(r[0]) == (p[31] >> 7)) sub(r[0], gf0, r[0]);
    mul(r[3], r[0], r[1]);
    return true;
}
const u8 *bytes(const std::string &s) { return reinterpret_cast<const u8 *>(s.data()); }
std::string text(const u8 *p) { return std::string(reinterpret_cast<const char *>(p), 32); }

std::string expand(const std::string &seed) {
    std::string d = sha512(seed);
    d[0] = char(u8(d[0]) & 248);
    d[31] = char((u8(d[31]) & 127) | 64);
    return d;
}
} // namespace

std::string ed25519PublicKey(const std::string &seed) {
    if (seed.size() != 32) return "";
    gf p[4];
    u8 pk[32];
    scalarBase(p, bytes(expand(seed)));
    packPoint(pk, p);
    return text(pk);
}

std::string ed25519Sign(const std::string &seed, const std::string &message) {
    if (seed.size() != 32) return "";
    const std::string d = expand(seed), pk = ed25519PublicKey(seed);
    u8 r[32], h[32], R[32], s[32];
    gf p[4];
    reduce(r, sha512(d.substr(32) + message));
    scalarBase(p, r);
    packPoint(R, p);
    reduce(h, sha512(text(R) + pk + message));
    i64 x[64] = {0};
    for (int i = 0; i < 32; i++) x[i] = r[i];
    for (int i = 0; i < 32; i++)
        for (int j = 0; j < 32; j++) x[i + j] += i64(h[i]) * u8(d[size_t(j)]);
    modL(s, x);
    return text(R) + text(s);
}

bool ed25519Verify(const std::string &publicKey, const std::string &message, const std::string &signature) {
    if (publicKey.size() != 32 || signature.size() != 64 || !belowL(bytes(signature) + 32)) return false;
    gf p[4], q[4];
    if (!unpackNegative(q, bytes(publicKey))) return false;
    u8 h[32], t[32];
    reduce(h, sha512(signature.substr(0, 32) + publicKey + message));
    scalarMult(p, q, h);
    scalarBase(q, bytes(signature) + 32);
    addPoint(p, q);
    packPoint(t, p);
    return same(bytes(signature), t);
}
