#include "Functions/Export/ApkPackager.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <ctime>
#include <initializer_list>
#include <random>
#include <utility>

namespace Sharp::Functions {
namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

// ---------------------------------------------------------------- helpers
void Put16(Bytes& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xff));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
}
void Put32(Bytes& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xff));
}
void Put64(Bytes& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xff));
}
uint16_t Get16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t Get32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
void Set32(Bytes& b, std::size_t off, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[off + i] = static_cast<uint8_t>((v >> (8 * i)) & 0xff);
}

uint32_t Crc32(const uint8_t* data, std::size_t size) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    return crc ^ 0xffffffffu;
}

// ---------------------------------------------------------------- SHA-256
struct Sha256 {
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                     0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint64_t total = 0;
    uint8_t block[64] = {};
    std::size_t blockLen = 0;
    static uint32_t Rot(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void Compress(const uint8_t* p) {
        static const uint32_t k[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(p[i*4]) << 24) | (uint32_t(p[i*4+1]) << 16) |
                   (uint32_t(p[i*4+2]) << 8) | uint32_t(p[i*4+3]);
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = Rot(w[i-15],7) ^ Rot(w[i-15],18) ^ (w[i-15] >> 3);
            uint32_t s1 = Rot(w[i-2],17) ^ Rot(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t s1 = Rot(e,6) ^ Rot(e,11) ^ Rot(e,25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + s1 + ch + k[i] + w[i];
            uint32_t s0 = Rot(a,2) ^ Rot(a,13) ^ Rot(a,22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = s0 + mj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    }
    void Update(const uint8_t* p, std::size_t n) {
        total += n;
        while (n > 0) {
            std::size_t take = std::min(n, 64 - blockLen);
            std::memcpy(block + blockLen, p, take);
            blockLen += take; p += take; n -= take;
            if (blockLen == 64) { Compress(block); blockLen = 0; }
        }
    }
    std::array<uint8_t,32> Final() {
        uint64_t bits = total * 8;
        uint8_t pad = 0x80; Update(&pad, 1); total -= 1;
        uint8_t zero = 0;
        while (blockLen != 56) { Update(&zero, 1); total -= 1; }
        uint8_t lenBuf[8];
        for (int i = 0; i < 8; ++i) lenBuf[i] = static_cast<uint8_t>((bits >> (56 - 8*i)) & 0xff);
        // feed length without touching total accounting
        for (int i = 0; i < 8; ++i) {
            block[blockLen++] = lenBuf[i];
            if (blockLen == 64) { Compress(block); blockLen = 0; }
        }
        std::array<uint8_t,32> out{};
        for (int i = 0; i < 8; ++i)
            for (int j = 0; j < 4; ++j)
                out[i*4+j] = static_cast<uint8_t>((h[i] >> (24 - 8*j)) & 0xff);
        return out;
    }
};
std::array<uint8_t,32> Sha256Of(const uint8_t* p, std::size_t n) {
    Sha256 s; s.Update(p, n); return s.Final();
}

// ---------------------------------------------------------------- RSA sign
// Per-project signing key, generated on the device on first export and
// stored as sharp-signing.key in the project folder (never inside the
// exported APK, never in this repository). Each game keeps its own key so
// updates install over previous versions; losing the file means future
// exports get a new key and Android will refuse to update the installed
// game. There is deliberately NO embedded/shared private key in the
// Engine: a key shipped in the source would let anyone sign as any game.

struct SigningKey {
    Bytes modulus;          // 256 bytes, big-endian
    Bytes privateExponent;  // big-endian
    Bytes certDer;
    Bytes spkiDer;
};

using BigNum = std::vector<uint32_t>; // little-endian limbs

void NormalizeBig(BigNum& a) {
    while (a.size() > 1 && a.back() == 0) a.pop_back();
    if (a.empty()) a.push_back(0);
}
BigNum FromBytesBE(const uint8_t* p, std::size_t n) {
    BigNum out((n + 3) / 4, 0);
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t fromEnd = n - 1 - i;
        out[fromEnd / 4] |= static_cast<uint32_t>(p[i]) << (8 * (fromEnd % 4));
    }
    NormalizeBig(out);
    return out;
}
Bytes ToBytesBE(const BigNum& a, std::size_t size) {
    Bytes out(size, 0);
    for (std::size_t i = 0; i < a.size() && i * 4 < size; ++i)
        for (int j = 0; j < 4; ++j) {
            std::size_t pos = i * 4 + j;
            if (pos < size)
                out[size - 1 - pos] =
                    static_cast<uint8_t>((a[i] >> (8 * j)) & 0xff);
        }
    return out;
}
int CmpBig(const BigNum& a, const BigNum& b) {
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    for (std::size_t i = a.size(); i-- > 0;)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
BigNum AddBig(const BigNum& a, const BigNum& b) {
    BigNum out(std::max(a.size(), b.size()) + 1, 0);
    uint64_t carry = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        uint64_t cur = carry + (i < a.size() ? a[i] : 0) +
                       (i < b.size() ? b[i] : 0);
        out[i] = static_cast<uint32_t>(cur);
        carry = cur >> 32;
    }
    NormalizeBig(out);
    return out;
}
// Requires a >= b.
BigNum SubBig(BigNum a, const BigNum& b) {
    int64_t borrow = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        int64_t cur = static_cast<int64_t>(a[i]) - borrow -
                      (i < b.size() ? static_cast<int64_t>(b[i]) : 0);
        if (cur < 0) { cur += (int64_t(1) << 32); borrow = 1; }
        else borrow = 0;
        a[i] = static_cast<uint32_t>(cur);
    }
    NormalizeBig(a);
    return a;
}
bool IsEvenBig(const BigNum& a) { return (a[0] & 1u) == 0; }
bool IsOneBig(const BigNum& a) { return a.size() == 1 && a[0] == 1; }
void Shr1Big(BigNum& a) {
    uint32_t carry = 0;
    for (std::size_t i = a.size(); i-- > 0;) {
        uint32_t next = a[i] & 1u;
        a[i] = (a[i] >> 1) | (carry << 31);
        carry = next;
    }
    NormalizeBig(a);
}
uint32_t ModSmallBig(const BigNum& a, uint32_t m) {
    uint64_t rem = 0;
    for (std::size_t i = a.size(); i-- > 0;)
        rem = ((rem << 32) | a[i]) % m;
    return static_cast<uint32_t>(rem);
}
BigNum MulBig(const BigNum& a, const BigNum& b) {
    BigNum out(a.size() + b.size(), 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        uint64_t carry = 0;
        for (std::size_t j = 0; j < b.size(); ++j) {
            uint64_t cur = out[i + j] +
                           static_cast<uint64_t>(a[i]) * b[j] + carry;
            out[i + j] = static_cast<uint32_t>(cur);
            carry = cur >> 32;
        }
        out[i + b.size()] = static_cast<uint32_t>(carry);
    }
    NormalizeBig(out);
    return out;
}

// Montgomery multiplication: fast enough to generate RSA-2048 primes and
// sign on a phone, unlike bit-by-bit long division.
struct Montgomery {
    BigNum n;
    std::size_t k = 0;   // limbs
    uint32_t nPrime = 0; // -n^-1 mod 2^32
    BigNum r2;           // R^2 mod n, R = 2^(32k)

    explicit Montgomery(BigNum modulus) : n(std::move(modulus)) {
        k = n.size();
        uint32_t inv = 1;
        for (int i = 0; i < 5; ++i) inv = inv * (2 - n[0] * inv);
        nPrime = 0u - inv;
        // R^2 mod n by repeated doubling.
        BigNum r(1, 1);
        for (std::size_t i = 0; i < 64 * k; ++i) {
            r = AddBig(r, r);
            if (CmpBig(r, n) >= 0) r = SubBig(r, n);
        }
        r2 = r;
    }
    BigNum Mul(const BigNum& a, const BigNum& b) const {
        BigNum t(2 * k + 2, 0);
        for (std::size_t i = 0; i < k; ++i) {
            uint64_t carry = 0;
            uint32_t ai = i < a.size() ? a[i] : 0;
            for (std::size_t j = 0; j < k; ++j) {
                uint64_t cur = t[i + j] +
                               static_cast<uint64_t>(ai) *
                                   (j < b.size() ? b[j] : 0) +
                               carry;
                t[i + j] = static_cast<uint32_t>(cur);
                carry = cur >> 32;
            }
            std::size_t pos = i + k;
            while (carry) {
                uint64_t cur = static_cast<uint64_t>(t[pos]) + carry;
                t[pos] = static_cast<uint32_t>(cur);
                carry = cur >> 32;
                ++pos;
            }
        }
        for (std::size_t i = 0; i < k; ++i) {
            uint32_t m = t[i] * nPrime;
            uint64_t carry = 0;
            for (std::size_t j = 0; j < k; ++j) {
                uint64_t cur = t[i + j] +
                               static_cast<uint64_t>(m) * n[j] + carry;
                t[i + j] = static_cast<uint32_t>(cur);
                carry = cur >> 32;
            }
            std::size_t pos = i + k;
            while (carry) {
                uint64_t cur = static_cast<uint64_t>(t[pos]) + carry;
                t[pos] = static_cast<uint32_t>(cur);
                carry = cur >> 32;
                ++pos;
            }
        }
        BigNum out(t.begin() + static_cast<std::ptrdiff_t>(k), t.end());
        NormalizeBig(out);
        if (CmpBig(out, n) >= 0) out = SubBig(out, n);
        return out;
    }
    BigNum ToMont(const BigNum& a) const { return Mul(a, r2); }
    BigNum FromMont(const BigNum& a) const { return Mul(a, BigNum(1, 1)); }
    BigNum Pow(const BigNum& base, const BigNum& exp) const {
        BigNum result = ToMont(BigNum(1, 1));
        BigNum b = ToMont(base);
        std::size_t bits = exp.size() * 32;
        for (std::size_t i = bits; i-- > 0;) {
            result = Mul(result, result);
            if ((exp[i / 32] >> (i % 32)) & 1u) result = Mul(result, b);
        }
        return FromMont(result);
    }
};

// Modular inverse for odd modulus (binary extended GCD). Returns empty
// when not invertible.
BigNum ModInverseBig(const BigNum& a, const BigNum& mod) {
    struct Signed {
        bool neg = false;
        BigNum mag{0};
    };
    auto addSigned = [](Signed x, const Signed& y) {
        if (x.neg == y.neg) {
            x.mag = AddBig(x.mag, y.mag);
            return x;
        }
        int cmp = CmpBig(x.mag, y.mag);
        if (cmp == 0) return Signed{false, BigNum(1, 0)};
        if (cmp > 0) { x.mag = SubBig(x.mag, y.mag); return x; }
        return Signed{y.neg, SubBig(y.mag, x.mag)};
    };
    auto halveEven = [](Signed x) {
        Shr1Big(x.mag);
        if (x.mag.size() == 1 && x.mag[0] == 0) x.neg = false;
        return x;
    };
    BigNum u = a, v = mod;
    Signed x1{false, BigNum(1, 1)}, x2{false, BigNum(1, 0)};
    while (!IsOneBig(u) && !IsOneBig(v)) {
        while (IsEvenBig(u)) {
            Shr1Big(u);
            if (IsEvenBig(x1.mag)) x1 = halveEven(x1);
            else x1 = halveEven(addSigned(x1, Signed{false, mod}));
        }
        while (IsEvenBig(v)) {
            Shr1Big(v);
            if (IsEvenBig(x2.mag)) x2 = halveEven(x2);
            else x2 = halveEven(addSigned(x2, Signed{false, mod}));
        }
        if (CmpBig(u, v) >= 0) {
            u = SubBig(u, v);
            x1 = addSigned(x1, Signed{!x2.neg, x2.mag});
        } else {
            v = SubBig(v, u);
            x2 = addSigned(x2, Signed{!x1.neg, x1.mag});
        }
        if ((u.size() == 1 && u[0] == 0) || (v.size() == 1 && v[0] == 0))
            return {};
    }
    Signed result = IsOneBig(u) ? x1 : x2;
    if (!result.neg) {
        while (CmpBig(result.mag, mod) >= 0)
            result.mag = SubBig(result.mag, mod);
        return result.mag;
    }
    BigNum mag = result.mag;
    while (CmpBig(mag, mod) >= 0) mag = SubBig(mag, mod);
    if (mag.size() == 1 && mag[0] == 0) return mag;
    return SubBig(mod, mag);
}

Bytes RandomBytes(std::size_t count) {
    Bytes out(count);
    std::random_device rd;
    for (std::size_t i = 0; i < count; i += 4) {
        uint32_t v = rd();
        for (int j = 0; j < 4 && i + j < count; ++j)
            out[i + j] = static_cast<uint8_t>((v >> (8 * j)) & 0xff);
    }
    return out;
}

bool IsProbablePrime(const BigNum& candidate) {
    static const uint32_t kSmallPrimes[] = {
        3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61,
        67, 71, 73, 79, 83, 89, 97, 101, 103, 107, 109, 113, 127, 131,
        137, 139, 149, 151, 157, 163, 167, 173, 179, 181, 191, 193, 197,
        199, 211, 223, 227, 229, 233, 239, 241, 251, 257, 263, 269, 271,
        277, 281, 283, 293, 307, 311, 313, 317, 331, 337, 347, 349, 353,
        359, 367, 373, 379, 383, 389, 397, 401, 409, 419, 421, 431, 433,
        439, 443, 449, 457, 461, 463, 467, 479, 487, 491, 499, 503, 509,
        521, 523, 541, 547, 557, 563, 571, 577, 587, 593, 599, 601, 607,
        613, 617, 619, 631, 641, 643, 647, 653, 659, 661, 673, 677, 683,
        691, 701, 709, 719, 727, 733, 739, 743, 751, 757, 761, 769, 773,
        787, 797, 809, 811, 821, 823, 827, 829, 839, 853, 857, 859, 863,
        877, 881, 883, 887, 907, 911, 919, 929, 937, 941, 947, 953, 967,
        971, 977, 983, 991, 997};
    for (uint32_t p : kSmallPrimes)
        if (ModSmallBig(candidate, p) == 0) return false;
    // Miller-Rabin: candidate - 1 = 2^s * d, d odd.
    BigNum d = SubBig(candidate, BigNum(1, 1));
    int s = 0;
    while (IsEvenBig(d)) { Shr1Big(d); ++s; }
    Montgomery mont(candidate);
    BigNum oneMont = mont.ToMont(BigNum(1, 1));
    BigNum minusOneMont =
        mont.ToMont(SubBig(candidate, BigNum(1, 1)));
    static const uint32_t kBases[] = {2, 3, 5, 7, 11, 13,
                                      17, 19, 23, 29, 31, 37};
    for (uint32_t base : kBases) {
        BigNum x = mont.ToMont(mont.Pow(BigNum(1, base), d));
        if (CmpBig(x, oneMont) == 0 || CmpBig(x, minusOneMont) == 0)
            continue;
        bool composite = true;
        for (int r = 1; r < s; ++r) {
            x = mont.Mul(x, x);
            if (CmpBig(x, minusOneMont) == 0) { composite = false; break; }
        }
        if (composite) return false;
    }
    return true;
}

BigNum GeneratePrime1024() {
    while (true) {
        Bytes raw = RandomBytes(128);
        raw[0] |= 0xc0;  // top two bits: product stays 2048-bit
        raw[127] |= 0x01;
        BigNum candidate = FromBytesBE(raw.data(), raw.size());
        // e = 65537 must be coprime with p - 1.
        if (ModSmallBig(SubBig(candidate, BigNum(1, 1)), 65537) == 0)
            continue;
        if (IsProbablePrime(candidate)) return candidate;
    }
}

// ------------------------------------------------------------- DER / X.509
Bytes DerLength(std::size_t len) {
    Bytes out;
    if (len < 128) {
        out.push_back(static_cast<uint8_t>(len));
        return out;
    }
    Bytes tmp;
    while (len) {
        tmp.insert(tmp.begin(), static_cast<uint8_t>(len & 0xff));
        len >>= 8;
    }
    out.push_back(static_cast<uint8_t>(0x80 | tmp.size()));
    out.insert(out.end(), tmp.begin(), tmp.end());
    return out;
}
Bytes DerTlv(uint8_t tag, const Bytes& content) {
    Bytes out{tag};
    Bytes len = DerLength(content.size());
    out.insert(out.end(), len.begin(), len.end());
    out.insert(out.end(), content.begin(), content.end());
    return out;
}
Bytes DerConcat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const Bytes& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}
Bytes DerInteger(const Bytes& bigEndian) {
    Bytes value = bigEndian;
    std::size_t first = 0;
    while (first + 1 < value.size() && value[first] == 0) ++first;
    if (first) value.erase(value.begin(),
                           value.begin() + static_cast<std::ptrdiff_t>(first));
    if (value.empty()) value.push_back(0);
    if (value[0] & 0x80) value.insert(value.begin(), 0);
    return DerTlv(0x02, value);
}
Bytes DerOid(std::initializer_list<uint8_t> encoded) {
    return DerTlv(0x06, Bytes(encoded));
}
Bytes DerName() {
    auto rdn = [](std::initializer_list<uint8_t> oid, const char* value) {
        Bytes utf8(value, value + std::strlen(value));
        return DerTlv(0x31, DerConcat({DerTlv(0x30, DerConcat(
                                           {DerOid(oid), DerTlv(0x0c, utf8)}))}));
    };
    return DerTlv(0x30, DerConcat({rdn({0x55, 0x04, 0x03}, "Sharp Engine Game"),
                                   rdn({0x55, 0x04, 0x0a}, "Kivorny")}));
}
Bytes DerGeneralizedTime(std::time_t when) {
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &when);
#else
    gmtime_r(&when, &tm);
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d%02dZ",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                  tm.tm_min, tm.tm_sec);
    return DerTlv(0x18, Bytes(buf, buf + std::strlen(buf)));
}
Bytes RsaAlgorithmId() {
    // sha256WithRSAEncryption
    return DerTlv(0x30, DerConcat({DerOid({0x2a, 0x86, 0x48, 0x86, 0xf7,
                                           0x0d, 0x01, 0x01, 0x0b}),
                                   DerTlv(0x05, Bytes())}));
}

Bytes RsaSignPkcs1Sha256(const Bytes& message, const SigningKey& key) {
    auto digest = Sha256Of(message.data(), message.size());
    static const uint8_t kDigestInfoPrefix[] = {
        0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
    const std::size_t keyBytes = key.modulus.size();
    Bytes em(keyBytes, 0xff);
    em[0] = 0x00; em[1] = 0x01;
    std::size_t tail = sizeof(kDigestInfoPrefix) + digest.size();
    em[keyBytes - tail - 1] = 0x00;
    std::memcpy(em.data() + keyBytes - tail, kDigestInfoPrefix,
                sizeof(kDigestInfoPrefix));
    std::memcpy(em.data() + keyBytes - digest.size(), digest.data(),
                digest.size());
    Montgomery mont(FromBytesBE(key.modulus.data(), key.modulus.size()));
    BigNum result = mont.Pow(
        FromBytesBE(em.data(), em.size()),
        FromBytesBE(key.privateExponent.data(), key.privateExponent.size()));
    return ToBytesBE(result, keyBytes);
}

SigningKey GenerateSigningKey() {
    BigNum p = GeneratePrime1024();
    BigNum q = GeneratePrime1024();
    while (CmpBig(p, q) == 0) q = GeneratePrime1024();
    BigNum n = MulBig(p, q);
    BigNum phi = MulBig(SubBig(p, BigNum(1, 1)), SubBig(q, BigNum(1, 1)));
    BigNum d = ModInverseBig(BigNum(1, 65537), phi);

    SigningKey key;
    key.modulus = ToBytesBE(n, 256);
    Bytes dBytes = ToBytesBE(d, 256);
    std::size_t first = 0;
    while (first + 1 < dBytes.size() && dBytes[first] == 0) ++first;
    key.privateExponent.assign(dBytes.begin() +
                                   static_cast<std::ptrdiff_t>(first),
                               dBytes.end());

    Bytes publicKey = DerTlv(
        0x30, DerConcat({DerInteger(key.modulus),
                         DerInteger(Bytes{0x01, 0x00, 0x01})}));
    Bytes bitStringPublic{0};
    bitStringPublic.insert(bitStringPublic.end(), publicKey.begin(),
                           publicKey.end());
    key.spkiDer = DerTlv(
        0x30,
        DerConcat({DerTlv(0x30, DerConcat({DerOid({0x2a, 0x86, 0x48, 0x86,
                                                   0xf7, 0x0d, 0x01, 0x01,
                                                   0x01}),
                                           DerTlv(0x05, Bytes())})),
                   DerTlv(0x03, bitStringPublic)}));

    Bytes serial = RandomBytes(16);
    serial[0] &= 0x7f;
    if (serial[0] == 0) serial[0] = 1;
    std::time_t now = std::time(nullptr);
    Bytes name = DerName();
    Bytes tbs = DerTlv(
        0x30,
        DerConcat({
            DerTlv(0xa0, DerInteger(Bytes{2})),
            DerInteger(serial),
            RsaAlgorithmId(),
            name,
            DerTlv(0x30, DerConcat({DerGeneralizedTime(now - 86400),
                                    DerGeneralizedTime(
                                        now + 30LL * 365 * 86400)})),
            name,
            key.spkiDer,
        }));
    Bytes signature = RsaSignPkcs1Sha256(tbs, key);
    Bytes bitStringSig{0};
    bitStringSig.insert(bitStringSig.end(), signature.begin(),
                        signature.end());
    key.certDer = DerTlv(0x30, DerConcat({tbs, RsaAlgorithmId(),
                                          DerTlv(0x03, bitStringSig)}));
    return key;
}

std::string ToHex(const Bytes& bytes) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (uint8_t b : bytes) {
        out += digits[b >> 4];
        out += digits[b & 0xf];
    }
    return out;
}
bool FromHex(const std::string& hex, Bytes& out) {
    if (hex.size() % 2) return false;
    out.clear();
    auto value = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        int hi = value(hex[i]), lo = value(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return true;
}

bool LoadSigningKey(const fs::path& path, SigningKey& key) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    if (!std::getline(in, line) || line != "SHARP-SIGNING-KEY-1")
        return false;
    auto readField = [&](const char* name, Bytes& out) {
        std::string l;
        if (!std::getline(in, l)) return false;
        std::string prefix = std::string(name) + "=";
        if (l.rfind(prefix, 0) != 0) return false;
        return FromHex(l.substr(prefix.size()), out);
    };
    if (!readField("modulus", key.modulus) ||
        !readField("privateExponent", key.privateExponent) ||
        !readField("cert", key.certDer) ||
        !readField("spki", key.spkiDer))
        return false;
    return key.modulus.size() == 256 && (key.modulus.back() & 1) &&
           !key.privateExponent.empty() && key.privateExponent.size() <= 256 &&
           !key.certDer.empty() && !key.spkiDer.empty();
}

bool SaveSigningKey(const fs::path& path, const SigningKey& key) {
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << "SHARP-SIGNING-KEY-1\n";
        out << "modulus=" << ToHex(key.modulus) << "\n";
        out << "privateExponent=" << ToHex(key.privateExponent) << "\n";
        out << "cert=" << ToHex(key.certDer) << "\n";
        out << "spki=" << ToHex(key.spkiDer) << "\n";
        if (!out) return false;
    }
    std::error_code ec;
    fs::permissions(tmp, fs::perms::owner_read | fs::perms::owner_write,
                    fs::perm_options::replace, ec);
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(path, ec);
        ec.clear();
        fs::rename(tmp, path, ec);
    }
    return !ec;
}

// Loads the project key, generating and persisting one on first export.
bool EnsureSigningKey(const fs::path& projectRoot, SigningKey& key,
                      const ApkPackager::LogFn& log, std::string& error) {
    fs::path path = projectRoot / "sharp-signing.key";
    std::error_code ec;
    if (fs::exists(path, ec)) {
        if (LoadSigningKey(path, key)) return true;
        error = "O arquivo sharp-signing.key do projeto esta corrompido. "
                "Restaura o backup dele ou apaga o arquivo para gerar uma "
                "chave nova (o jogo instalado nao vai aceitar atualizacao "
                "com chave nova).";
        return false;
    }
    if (log)
        log("Gerando a chave de assinatura deste jogo (so na primeira vez, "
            "pode demorar alguns segundos)...");
    key = GenerateSigningKey();
    if (!SaveSigningKey(path, key)) {
        error = "Nao consegui salvar a chave de assinatura em " +
                path.string() + ".";
        return false;
    }
    if (log)
        log("Chave salva em sharp-signing.key na pasta do projeto. "
            "Faz backup dela: sem ela nao da para atualizar o jogo "
            "instalado.");
    return true;
}

// ---------------------------------------------------------------- zip
struct ZipEntry {
    std::string name;
    Bytes data;
    bool store = false;
};

bool InflateRaw(const uint8_t* p, std::size_t n, std::size_t expected, Bytes& out) {
    out.assign(expected, 0);
    z_stream zs{};
    zs.next_in = const_cast<Bytef*>(p);
    zs.avail_in = static_cast<uInt>(n);
    zs.next_out = out.data();
    zs.avail_out = static_cast<uInt>(expected);
    if (inflateInit2(&zs, -15) != Z_OK) return false;
    int rc = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    return (rc == Z_STREAM_END || rc == Z_OK) && zs.total_out == expected;
}
bool DeflateRaw(const Bytes& in, Bytes& out) {
    z_stream zs{};
    if (deflateInit2(&zs, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) return false;
    out.assign(deflateBound(&zs, static_cast<uLong>(in.size())) + 64, 0);
    zs.next_in = const_cast<Bytef*>(in.data());
    zs.avail_in = static_cast<uInt>(in.size());
    zs.next_out = out.data();
    zs.avail_out = static_cast<uInt>(out.size());
    int rc = deflate(&zs, Z_FINISH);
    std::size_t produced = zs.total_out;
    deflateEnd(&zs);
    if (rc != Z_STREAM_END) return false;
    out.resize(produced);
    return true;
}

bool ReadZip(const Bytes& zip, std::vector<ZipEntry>& entries, std::string& error) {
    if (zip.size() < 22) { error = "Template inválido (muito pequeno)."; return false; }
    std::size_t eocd = SIZE_MAX;
    for (std::size_t i = zip.size() - 22;; --i) {
        if (Get32(zip.data() + i) == 0x06054b50u) { eocd = i; break; }
        if (i == 0) break;
    }
    if (eocd == SIZE_MAX) { error = "Template inválido (sem diretório zip)."; return false; }
    uint32_t count = Get16(zip.data() + eocd + 10);
    uint32_t cdOffset = Get32(zip.data() + eocd + 16);
    std::size_t pos = cdOffset;
    for (uint32_t i = 0; i < count; ++i) {
        if (pos + 46 > zip.size() || Get32(zip.data() + pos) != 0x02014b50u) {
            error = "Template inválido (diretório corrompido)."; return false;
        }
        uint16_t method = Get16(zip.data() + pos + 10);
        uint32_t compSize = Get32(zip.data() + pos + 20);
        uint32_t rawSize = Get32(zip.data() + pos + 24);
        uint16_t nameLen = Get16(zip.data() + pos + 28);
        uint16_t extraLen = Get16(zip.data() + pos + 30);
        uint16_t commentLen = Get16(zip.data() + pos + 32);
        uint32_t localOffset = Get32(zip.data() + pos + 42);
        std::string name(reinterpret_cast<const char*>(zip.data() + pos + 46), nameLen);
        pos += 46 + nameLen + extraLen + commentLen;
        if (!name.empty() && name.back() == '/') continue;
        if (localOffset + 30 > zip.size() || Get32(zip.data() + localOffset) != 0x04034b50u) {
            error = "Template inválido (entrada corrompida)."; return false;
        }
        uint16_t lName = Get16(zip.data() + localOffset + 26);
        uint16_t lExtra = Get16(zip.data() + localOffset + 28);
        std::size_t dataPos = localOffset + 30 + lName + lExtra;
        if (dataPos + compSize > zip.size()) { error = "Template truncado."; return false; }
        ZipEntry entry;
        entry.name = name;
        entry.store = (method == 0);
        if (method == 0) {
            entry.data.assign(zip.begin() + dataPos, zip.begin() + dataPos + compSize);
        } else if (method == 8) {
            if (!InflateRaw(zip.data() + dataPos, compSize, rawSize, entry.data)) {
                error = "Não consegui ler " + name + " do template."; return false;
            }
        } else {
            error = "Método de compressão não suportado no template."; return false;
        }
        entries.push_back(std::move(entry));
    }
    return true;
}

// Writes zip with zipalign padding for stored entries; returns bytes and
// the offset where the central directory starts.
Bytes WriteZip(const std::vector<ZipEntry>& entries, std::size_t& cdOffsetOut) {
    Bytes out;
    struct Central { std::string name; uint16_t method; uint32_t crc, comp, raw, offset; };
    std::vector<Central> centrals;
    for (const auto& e : entries) {
        Bytes payload;
        uint16_t method = 0;
        bool store = e.store || e.data.empty();
        if (!store) {
            if (DeflateRaw(e.data, payload) && payload.size() < e.data.size()) method = 8;
            else { payload = e.data; store = true; }
        }
        if (store) payload = e.data;
        uint32_t crc = Crc32(e.data.data(), e.data.size());
        std::size_t localOffset = out.size();
        // zipalign: stored data aligned (4096 for .so, 4 otherwise)
        std::size_t align = 1;
        if (store) {
            bool isSo = e.name.size() > 3 && e.name.compare(e.name.size() - 3, 3, ".so") == 0;
            align = isSo ? 4096 : 4;
        }
        std::size_t headerLen = 30 + e.name.size();
        std::size_t pad = 0;
        if (align > 1) {
            std::size_t dataStart = localOffset + headerLen + 4; // + extra header
            pad = (align - (dataStart % align)) % align;
        }
        Put32(out, 0x04034b50u);
        Put16(out, 20);            // version needed
        Put16(out, 0x0800);        // UTF-8 names
        Put16(out, method);
        Put16(out, 0); Put16(out, 0x21); // time/date 1980-01-01
        Put32(out, crc);
        Put32(out, static_cast<uint32_t>(payload.size()));
        Put32(out, static_cast<uint32_t>(e.data.size()));
        Put16(out, static_cast<uint16_t>(e.name.size()));
        Put16(out, align > 1 ? static_cast<uint16_t>(4 + pad) : 0);
        out.insert(out.end(), e.name.begin(), e.name.end());
        if (align > 1) {
            Put16(out, 0xd935); // zipalign extra field id
            Put16(out, static_cast<uint16_t>(pad));
            out.insert(out.end(), pad, 0);
        }
        out.insert(out.end(), payload.begin(), payload.end());
        centrals.push_back({e.name, method, crc,
                            static_cast<uint32_t>(payload.size()),
                            static_cast<uint32_t>(e.data.size()),
                            static_cast<uint32_t>(localOffset)});
    }
    cdOffsetOut = out.size();
    for (const auto& c : centrals) {
        Put32(out, 0x02014b50u);
        Put16(out, 20); Put16(out, 20);
        Put16(out, 0x0800);
        Put16(out, c.method);
        Put16(out, 0); Put16(out, 0x21);
        Put32(out, c.crc); Put32(out, c.comp); Put32(out, c.raw);
        Put16(out, static_cast<uint16_t>(c.name.size()));
        Put16(out, 0); Put16(out, 0); Put16(out, 0); Put16(out, 0);
        Put32(out, 0);
        Put32(out, c.offset);
        out.insert(out.end(), c.name.begin(), c.name.end());
    }
    std::size_t cdSize = out.size() - cdOffsetOut;
    Put32(out, 0x06054b50u);
    Put16(out, 0); Put16(out, 0);
    Put16(out, static_cast<uint16_t>(centrals.size()));
    Put16(out, static_cast<uint16_t>(centrals.size()));
    Put32(out, static_cast<uint32_t>(cdSize));
    Put32(out, static_cast<uint32_t>(cdOffsetOut));
    Put16(out, 0);
    return out;
}

// ---------------------------------------------------------------- AXML
struct AxmlDoc {
    std::vector<std::string> strings;
    // Raw chunks after the string pool, in order (resource map, namespaces,
    // elements). Element chunks are edited in place / inserted / removed.
    std::vector<Bytes> chunks;
};

std::string Utf16ToUtf8(const uint16_t* p, std::size_t n) {
    std::string out;
    for (std::size_t i = 0; i < n; ++i) {
        uint32_t cp = p[i];
        if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < n) {
            uint32_t lo = p[i + 1];
            if (lo >= 0xdc00 && lo <= 0xdfff) {
                cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                ++i;
            }
        }
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) {
            out += static_cast<char>(0xc0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3f));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xe0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
            out += static_cast<char>(0x80 | (cp & 0x3f));
        } else {
            out += static_cast<char>(0xf0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3f));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
            out += static_cast<char>(0x80 | (cp & 0x3f));
        }
    }
    return out;
}

bool ParseAxml(const Bytes& data, AxmlDoc& doc, std::string& error) {
    if (data.size() < 8 || Get16(data.data()) != 0x0003) {
        error = "AndroidManifest do template inválido."; return false;
    }
    std::size_t pos = Get16(data.data() + 2);
    bool havePool = false;
    while (pos + 8 <= data.size()) {
        uint16_t type = Get16(data.data() + pos);
        uint32_t size = Get32(data.data() + pos + 4);
        if (size < 8 || pos + size > data.size()) { error = "Manifest corrompido."; return false; }
        if (type == 0x0001 && !havePool) {
            uint32_t count = Get32(data.data() + pos + 8);
            uint32_t flags = Get32(data.data() + pos + 16);
            uint32_t stringsStart = Get32(data.data() + pos + 20);
            bool utf8 = (flags & 0x100) != 0;
            for (uint32_t i = 0; i < count; ++i) {
                uint32_t off = Get32(data.data() + pos + 28 + i * 4);
                const uint8_t* p = data.data() + pos + stringsStart + off;
                if (utf8) {
                    // u8len (maybe 2 bytes), utf8len (maybe 2 bytes), bytes
                    if (p[0] & 0x80) p += 2; else p += 1;
                    uint32_t len;
                    if (p[0] & 0x80) { len = ((p[0] & 0x7f) << 8) | p[1]; p += 2; }
                    else { len = p[0]; p += 1; }
                    doc.strings.emplace_back(reinterpret_cast<const char*>(p), len);
                } else {
                    uint32_t len;
                    if (Get16(p) & 0x8000) {
                        len = ((Get16(p) & 0x7fff) << 16) | Get16(p + 2);
                        p += 4;
                    } else { len = Get16(p); p += 2; }
                    doc.strings.push_back(Utf16ToUtf8(
                        reinterpret_cast<const uint16_t*>(p), len));
                }
            }
            havePool = true;
        } else {
            doc.chunks.emplace_back(data.begin() + pos, data.begin() + pos + size);
        }
        pos += size;
    }
    if (!havePool) { error = "Manifest sem tabela de strings."; return false; }
    return true;
}

Bytes BuildStringPool(const std::vector<std::string>& strings) {
    Bytes body;
    std::vector<uint32_t> offsets;
    for (const auto& s : strings) {
        offsets.push_back(static_cast<uint32_t>(body.size()));
        // UTF-8 pool entry: utf16 len, utf8 len, bytes, NUL
        std::size_t u16len = 0;
        for (unsigned char c : s) if ((c & 0xc0) != 0x80) ++u16len;
        auto putLen = [&body](std::size_t len) {
            if (len >= 0x80) {
                body.push_back(static_cast<uint8_t>(0x80 | (len >> 8)));
                body.push_back(static_cast<uint8_t>(len & 0xff));
            } else body.push_back(static_cast<uint8_t>(len));
        };
        putLen(u16len);
        putLen(s.size());
        body.insert(body.end(), s.begin(), s.end());
        body.push_back(0);
    }
    while (body.size() % 4) body.push_back(0);
    Bytes out;
    uint32_t headerSize = 28;
    uint32_t stringsStart = headerSize + static_cast<uint32_t>(offsets.size()) * 4;
    Put16(out, 0x0001); Put16(out, static_cast<uint16_t>(headerSize));
    Put32(out, stringsStart + static_cast<uint32_t>(body.size()));
    Put32(out, static_cast<uint32_t>(strings.size()));
    Put32(out, 0);          // style count
    Put32(out, 0x100);      // UTF-8 flag
    Put32(out, stringsStart);
    Put32(out, 0);          // styles start
    for (uint32_t o : offsets) Put32(out, o);
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

Bytes BuildAxml(const AxmlDoc& doc) {
    Bytes pool = BuildStringPool(doc.strings);
    std::size_t total = 8 + pool.size();
    for (const auto& c : doc.chunks) total += c.size();
    Bytes out;
    Put16(out, 0x0003); Put16(out, 8); Put32(out, static_cast<uint32_t>(total));
    out.insert(out.end(), pool.begin(), pool.end());
    for (const auto& c : doc.chunks) out.insert(out.end(), c.begin(), c.end());
    return out;
}

uint32_t InternString(AxmlDoc& doc, const std::string& s) {
    for (std::size_t i = 0; i < doc.strings.size(); ++i)
        if (doc.strings[i] == s) return static_cast<uint32_t>(i);
    doc.strings.push_back(s);
    return static_cast<uint32_t>(doc.strings.size() - 1);
}
std::string StringAt(const AxmlDoc& doc, uint32_t idx) {
    return idx < doc.strings.size() ? doc.strings[idx] : std::string();
}

// Edits manifest identity: package, version, label, permissions.
bool PatchManifest(Bytes& manifest, const ApkIdentity& identity, std::string& error) {
    AxmlDoc doc;
    if (!ParseAxml(manifest, doc, error)) return false;
    const std::string kAndroidNs = "http://schemas.android.com/apk/res/android";

    auto setStringAttr = [&](Bytes& chunk, const std::string& attrName,
                             const std::string& value) {
        uint16_t attrCount = Get16(chunk.data() + 28);
        uint16_t attrStart = Get16(chunk.data() + 24);
        for (uint16_t i = 0; i < attrCount; ++i) {
            std::size_t a = 16 + attrStart + i * 20;
            if (StringAt(doc, Get32(chunk.data() + a + 4)) == attrName) {
                uint32_t idx = InternString(doc, value);
                Set32(chunk, a + 8, idx);              // rawValue
                chunk[a + 15] = 0x03;                  // TYPE_STRING
                Set32(chunk, a + 16, idx);             // data
                return;
            }
        }
    };
    auto setIntAttr = [&](Bytes& chunk, const std::string& attrName, int value) {
        uint16_t attrCount = Get16(chunk.data() + 28);
        uint16_t attrStart = Get16(chunk.data() + 24);
        for (uint16_t i = 0; i < attrCount; ++i) {
            std::size_t a = 16 + attrStart + i * 20;
            if (StringAt(doc, Get32(chunk.data() + a + 4)) == attrName) {
                Set32(chunk, a + 8, 0xffffffffu);
                chunk[a + 15] = 0x10;                  // TYPE_INT_DEC
                Set32(chunk, a + 16, static_cast<uint32_t>(value));
                return;
            }
        }
    };

    // First pass: identity attributes; remember where <application> starts
    // and drop template <uses-permission> elements when replacing them.
    std::vector<Bytes> kept;
    std::size_t applicationIndex = SIZE_MAX;
    bool skipNextEnd = false;
    for (auto& chunk : doc.chunks) {
        uint16_t type = Get16(chunk.data());
        if (skipNextEnd && type == 0x0103) { skipNextEnd = false; continue; }
        if (type == 0x0102) { // start element
            std::string element = StringAt(doc, Get32(chunk.data() + 20));
            if (element == "manifest") {
                if (!identity.packageName.empty())
                    setStringAttr(chunk, "package", identity.packageName);
                setIntAttr(chunk, "versionCode", identity.versionCode);
                setStringAttr(chunk, "versionName", identity.versionName);
            } else if (element == "uses-sdk") {
                // v2-only signing requires minSdk >= 24 (Android 7+).
                setIntAttr(chunk, "minSdkVersion", 24);
            } else if (element == "application" || element == "activity") {
                if (element == "application") applicationIndex = kept.size();
                if (!identity.appName.empty())
                    setStringAttr(chunk, "label", identity.appName);
            } else if (element == "uses-permission") {
                skipNextEnd = true;
                continue;
            }
        }
        kept.push_back(chunk);
    }
    doc.chunks = std::move(kept);

    if (!identity.permissions.empty()) {
        uint32_t nsIdx = InternString(doc, kAndroidNs);
        uint32_t elementIdx = InternString(doc, "uses-permission");
        uint32_t nameIdx = InternString(doc, "name");
        std::vector<Bytes> permissionChunks;
        for (const auto& perm : identity.permissions) {
            uint32_t valueIdx = InternString(doc, perm);
            Bytes start;
            Put16(start, 0x0102); Put16(start, 16); Put32(start, 36 + 20);
            Put32(start, 0); Put32(start, 0xffffffffu);       // line, comment
            Put32(start, 0xffffffffu);                        // element ns
            Put32(start, elementIdx);                         // element name
            Put16(start, 20); Put16(start, 20);               // attr start/size
            Put16(start, 1);                                  // attr count
            Put16(start, 0); Put16(start, 0); Put16(start, 0);
            Put32(start, nsIdx); Put32(start, nameIdx);
            Put32(start, valueIdx);
            Put16(start, 8); start.push_back(0); start.push_back(0x03);
            Put32(start, valueIdx);
            Bytes end;
            Put16(end, 0x0103); Put16(end, 16); Put32(end, 24);
            Put32(end, 0); Put32(end, 0xffffffffu);
            Put32(end, 0xffffffffu); Put32(end, elementIdx);
            permissionChunks.push_back(std::move(start));
            permissionChunks.push_back(std::move(end));
        }
        std::size_t insertAt = (applicationIndex == SIZE_MAX)
                                   ? doc.chunks.size() : applicationIndex;
        doc.chunks.insert(doc.chunks.begin() + static_cast<std::ptrdiff_t>(insertAt),
                          permissionChunks.begin(), permissionChunks.end());
    }

    manifest = BuildAxml(doc);
    return true;
}

// ---------------------------------------------------------------- signing
void PutLenPrefixed(Bytes& out, const Bytes& value) {
    Put32(out, static_cast<uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}

Bytes BuildSigningBlock(const Bytes& zip, std::size_t cdOffset,
                        const SigningKey& key) {
    // Content digest per APK Signature Scheme v2.
    std::size_t eocdPos = zip.size() - 22;
    Bytes eocd(zip.begin() + eocdPos, zip.end());
    Set32(eocd, 16, static_cast<uint32_t>(cdOffset)); // CD offset -> block start
    struct Section { const uint8_t* p; std::size_t n; };
    std::vector<Section> sections = {
        {zip.data(), cdOffset},
        {zip.data() + cdOffset, eocdPos - cdOffset},
        {eocd.data(), eocd.size()},
    };
    std::vector<std::array<uint8_t,32>> chunkDigests;
    for (const auto& s : sections) {
        std::size_t pos = 0;
        while (pos < s.n) {
            std::size_t take = std::min<std::size_t>(s.n - pos, 1024 * 1024);
            Sha256 h;
            uint8_t prefix = 0xa5;
            h.Update(&prefix, 1);
            uint8_t lenBuf[4];
            for (int i = 0; i < 4; ++i) lenBuf[i] = static_cast<uint8_t>((take >> (8*i)) & 0xff);
            h.Update(lenBuf, 4);
            h.Update(s.p + pos, take);
            chunkDigests.push_back(h.Final());
            pos += take;
        }
    }
    Sha256 top;
    uint8_t prefix = 0x5a;
    top.Update(&prefix, 1);
    uint8_t countBuf[4];
    uint32_t count = static_cast<uint32_t>(chunkDigests.size());
    for (int i = 0; i < 4; ++i) countBuf[i] = static_cast<uint8_t>((count >> (8*i)) & 0xff);
    top.Update(countBuf, 4);
    for (const auto& d : chunkDigests) top.Update(d.data(), d.size());
    auto contentDigest = top.Final();

    const uint32_t kSigAlgRsaPkcs1Sha256 = 0x0103;
    Bytes digestsSeq;
    {
        Bytes entry;
        Put32(entry, kSigAlgRsaPkcs1Sha256);
        PutLenPrefixed(entry, Bytes(contentDigest.begin(), contentDigest.end()));
        PutLenPrefixed(digestsSeq, entry);
    }
    Bytes certsSeq;
    PutLenPrefixed(certsSeq, key.certDer);
    Bytes signedData;
    PutLenPrefixed(signedData, digestsSeq);
    PutLenPrefixed(signedData, certsSeq);
    PutLenPrefixed(signedData, Bytes()); // additional attributes
    PutLenPrefixed(signedData, Bytes()); // trailing empty field (v2 format)

    Bytes signature = RsaSignPkcs1Sha256(signedData, key);
    Bytes signaturesSeq;
    {
        Bytes entry;
        Put32(entry, kSigAlgRsaPkcs1Sha256);
        PutLenPrefixed(entry, signature);
        PutLenPrefixed(signaturesSeq, entry);
    }
    Bytes signer;
    PutLenPrefixed(signer, signedData);
    PutLenPrefixed(signer, signaturesSeq);
    PutLenPrefixed(signer, key.spkiDer);
    Bytes signersSeq;
    {
        Bytes signerSeq;
        PutLenPrefixed(signerSeq, signer);
        PutLenPrefixed(signersSeq, signerSeq);
    }

    // Signing block: size, pairs, size, magic.
    uint64_t pairLen = 4 + signersSeq.size();
    Bytes block;
    uint64_t totalBlock = 8 + (8 + pairLen) + 8 + 16;
    Put64(block, totalBlock - 8);
    Put64(block, pairLen);
    Put32(block, 0x7109871au); // v2 block id
    block.insert(block.end(), signersSeq.begin(), signersSeq.end());
    Put64(block, totalBlock - 8);
    const char* magic = "APK Sig Block 42";
    block.insert(block.end(), magic, magic + 16);
    return block;
}

bool ReadFileBytes(const fs::path& path, Bytes& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

} // anonymous namespace

bool ApkPackager::BuildGameApk(const std::vector<uint8_t>& templateApk,
                               const std::string& projectPath,
                               const ApkIdentity& identity,
                               const std::string& outputApkPath,
                               const LogFn& log,
                               std::string* outError) {
    auto fail = [&](const std::string& message) {
        if (outError) *outError = message;
        if (log) log("ERRO: " + message);
        return false;
    };
    if (templateApk.empty())
        return fail("Template do jogo não encontrado dentro da Engine.");

    std::string error;
    std::vector<ZipEntry> entries;
    if (log) log("Abrindo template do jogo...");
    if (!ReadZip(templateApk, entries, error)) return fail(error);

    fs::path root(projectPath);
    Bytes icon;
    bool hasIcon = ReadFileBytes(root / "icon.png", icon);

    std::vector<ZipEntry> outEntries;
    bool sawManifest = false;
    for (auto& entry : entries) {
        const std::string& name = entry.name;
        if (name.rfind("META-INF/", 0) == 0) continue;              // old signature
        if (name == "assets/players/player-template.apk") continue; // nested template
        if (name.rfind("assets/game/", 0) == 0) continue;           // old game
        if (name == "AndroidManifest.xml") {
            sawManifest = true;
            if (log) log("Aplicando nome, package, versão e permissões...");
            if (!PatchManifest(entry.data, identity, error)) return fail(error);
            entry.store = false;
        }
        // Template resource names are obfuscated (res/BW.xml adaptive icon,
        // res/8c.png foreground, ...); every res/*.png in the template is a
        // launcher icon (legacy, round and adaptive foreground densities),
        // so replace them all with the project icon.
        if (hasIcon && name.rfind("res/", 0) == 0 &&
            name.size() > 4 && name.compare(name.size() - 4, 4, ".png") == 0) {
            entry.data = icon;
            entry.store = false;
        }
        if (name == "resources.arsc" ||
            (name.size() > 3 && name.compare(name.size() - 3, 3, ".so") == 0)) {
            entry.store = true; // must stay stored + aligned
        }
        outEntries.push_back(std::move(entry));
    }
    if (!sawManifest) return fail("Template sem AndroidManifest.xml.");

    if (log) log("Injetando cenas, scripts e assets do jogo...");
    std::error_code ec;
    int gameFiles = 0;
    auto addGameFile = [&](const fs::path& file, const std::string& arcName) {
        Bytes bytes;
        if (!ReadFileBytes(file, bytes)) return;
        ZipEntry entry;
        entry.name = arcName;
        entry.data = std::move(bytes);
        entry.store = false;
        outEntries.push_back(std::move(entry));
        ++gameFiles;
    };
    addGameFile(root / "project.sharp", "assets/game/project.sharp");
    if (hasIcon) addGameFile(root / "icon.png", "assets/game/icon.png");
    for (const char* dir : {"Scenes", "Scripts", "Assets"}) {
        fs::path base = root / dir;
        if (!fs::is_directory(base, ec)) continue;
        for (const auto& item : fs::recursive_directory_iterator(base, ec)) {
            if (!item.is_regular_file(ec)) continue;
            fs::path rel = fs::relative(item.path(), root, ec);
            addGameFile(item.path(), "assets/game/" + rel.generic_string());
        }
    }
    if (gameFiles == 0)
        return fail("Não encontrei os arquivos do projeto para exportar.");
    if (log) log(std::to_string(gameFiles) + " arquivos do jogo incluídos.");

    if (log) log("Montando e alinhando o APK...");
    std::size_t cdOffset = 0;
    Bytes zip = WriteZip(outEntries, cdOffset);

    SigningKey signingKey;
    if (!EnsureSigningKey(root, signingKey, log, error)) return fail(error);
    if (log) log("Assinando o APK...");
    // Signing block must start on a 4096-byte boundary; pad with zeros
    // before it (the padding is part of the digested contents).
    std::size_t pad = (4096 - (cdOffset % 4096)) % 4096;
    Bytes paddedZip(zip.begin(), zip.begin() + cdOffset);
    paddedZip.insert(paddedZip.end(), pad, 0);
    paddedZip.insert(paddedZip.end(), zip.begin() + cdOffset, zip.end());
    std::size_t paddedCdOffset = cdOffset + pad;
    Bytes block = BuildSigningBlock(paddedZip, paddedCdOffset, signingKey);
    Bytes finalApk;
    finalApk.insert(finalApk.end(), paddedZip.begin(),
                    paddedZip.begin() + paddedCdOffset);
    finalApk.insert(finalApk.end(), block.begin(), block.end());
    finalApk.insert(finalApk.end(), paddedZip.begin() + paddedCdOffset,
                    paddedZip.end());
    // EOCD central-directory offset shifts by the signing block size.
    std::size_t eocdPos = finalApk.size() - 22;
    Set32(finalApk, eocdPos + 16,
          static_cast<uint32_t>(paddedCdOffset + block.size()));

    fs::path output(outputApkPath);
    fs::create_directories(output.parent_path(), ec);
    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if (!out) return fail("Não consegui gravar o APK em " + outputApkPath + ".");
    out.write(reinterpret_cast<const char*>(finalApk.data()),
              static_cast<std::streamsize>(finalApk.size()));
    if (!out) return fail("Falha ao gravar o APK.");
    if (log) log("APK pronto: " + outputApkPath + " (" +
                 std::to_string(finalApk.size() / 1024) + " KB)");
    return true;
}


bool ApkPackager::EnsureProjectSigningKey(const std::string& projectPath,
                                          std::vector<uint8_t>& outCertDer,
                                          const LogFn& log,
                                          std::string* outError) {
    SigningKey key;
    std::string error;
    if (!EnsureSigningKey(fs::path(projectPath), key, log, error)) {
        if (outError) *outError = error;
        return false;
    }
    outCertDer = key.certDer;
    return true;
}

} // namespace Sharp::Functions
