#include "Functions/Export/ApkPackager.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>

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
// Engine game signing key (like a debug key: same for every exported game
// until per-user keys exist). Generated for Sharp Engine exports.
#include "ApkPackagerKey.inc"

using BigNum = std::vector<uint32_t>; // little-endian limbs
BigNum FromBytesBE(const uint8_t* p, std::size_t n) {
    BigNum out((n + 3) / 4, 0);
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t fromEnd = n - 1 - i;
        out[fromEnd / 4] |= static_cast<uint32_t>(p[i]) << (8 * (fromEnd % 4));
    }
    while (out.size() > 1 && out.back() == 0) out.pop_back();
    return out;
}
int CmpBig(const BigNum& a, const BigNum& b) {
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    for (std::size_t i = a.size(); i-- > 0;)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
BigNum SubBig(BigNum a, const BigNum& b) {
    int64_t borrow = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        int64_t cur = static_cast<int64_t>(a[i]) - borrow -
                      (i < b.size() ? static_cast<int64_t>(b[i]) : 0);
        if (cur < 0) { cur += (int64_t(1) << 32); borrow = 1; } else borrow = 0;
        a[i] = static_cast<uint32_t>(cur);
    }
    while (a.size() > 1 && a.back() == 0) a.pop_back();
    return a;
}
BigNum ModBig(BigNum a, const BigNum& mod) {
    // Bit-by-bit long division; sizes are small (<= 4096 bits).
    BigNum rem(1, 0);
    std::size_t bits = a.size() * 32;
    for (std::size_t i = bits; i-- > 0;) {
        uint32_t carry = (a[i / 32] >> (i % 32)) & 1u;
        for (std::size_t j = 0; j < rem.size(); ++j) {
            uint32_t next = rem[j] >> 31;
            rem[j] = (rem[j] << 1) | carry;
            carry = next;
        }
        if (carry) rem.push_back(carry);
        if (CmpBig(rem, mod) >= 0) rem = SubBig(rem, mod);
    }
    return rem;
}
BigNum MulModBig(const BigNum& a, const BigNum& b, const BigNum& mod) {
    BigNum prod(a.size() + b.size(), 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        uint64_t carry = 0;
        for (std::size_t j = 0; j < b.size(); ++j) {
            uint64_t cur = prod[i+j] + static_cast<uint64_t>(a[i]) * b[j] + carry;
            prod[i+j] = static_cast<uint32_t>(cur);
            carry = cur >> 32;
        }
        prod[i + b.size()] = static_cast<uint32_t>(carry);
    }
    while (prod.size() > 1 && prod.back() == 0) prod.pop_back();
    return ModBig(prod, mod);
}
Bytes RsaSignPkcs1Sha256(const Bytes& message) {
    auto digest = Sha256Of(message.data(), message.size());
    static const uint8_t kDigestInfoPrefix[] = {
        0x30,0x31,0x30,0x0d,0x06,0x09,0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01,0x05,0x00,0x04,0x20};
    const std::size_t keyBytes = kRsaModulusSize;
    Bytes em(keyBytes, 0xff);
    em[0] = 0x00; em[1] = 0x01;
    std::size_t tail = sizeof(kDigestInfoPrefix) + digest.size();
    em[keyBytes - tail - 1] = 0x00;
    std::memcpy(em.data() + keyBytes - tail, kDigestInfoPrefix, sizeof(kDigestInfoPrefix));
    std::memcpy(em.data() + keyBytes - digest.size(), digest.data(), digest.size());

    BigNum mod = FromBytesBE(kRsaModulus, kRsaModulusSize);
    BigNum exp = FromBytesBE(kRsaPrivateExponent, kRsaPrivateExponentSize);
    BigNum base = ModBig(FromBytesBE(em.data(), em.size()), mod);
    BigNum result(1, 1);
    std::size_t bits = exp.size() * 32;
    for (std::size_t i = 0; i < bits; ++i) {
        if ((exp[i / 32] >> (i % 32)) & 1u) result = MulModBig(result, base, mod);
        if (i + 1 < bits) base = MulModBig(base, base, mod);
    }
    Bytes out(keyBytes, 0);
    for (std::size_t i = 0; i < result.size() && i * 4 < keyBytes; ++i)
        for (int j = 0; j < 4; ++j) {
            std::size_t pos = i * 4 + j;
            if (pos < keyBytes) out[keyBytes - 1 - pos] = static_cast<uint8_t>((result[i] >> (8*j)) & 0xff);
        }
    return out;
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

Bytes BuildSigningBlock(const Bytes& zip, std::size_t cdOffset) {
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
    PutLenPrefixed(certsSeq, Bytes(kCertDer, kCertDer + kCertDerSize));
    Bytes signedData;
    PutLenPrefixed(signedData, digestsSeq);
    PutLenPrefixed(signedData, certsSeq);
    PutLenPrefixed(signedData, Bytes()); // additional attributes
    PutLenPrefixed(signedData, Bytes()); // trailing empty field (v2 format)

    Bytes signature = RsaSignPkcs1Sha256(signedData);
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
    PutLenPrefixed(signer, Bytes(kSpkiDer, kSpkiDer + kSpkiDerSize));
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

    if (log) log("Assinando o APK...");
    // Signing block must start on a 4096-byte boundary; pad with zeros
    // before it (the padding is part of the digested contents).
    std::size_t pad = (4096 - (cdOffset % 4096)) % 4096;
    Bytes paddedZip(zip.begin(), zip.begin() + cdOffset);
    paddedZip.insert(paddedZip.end(), pad, 0);
    paddedZip.insert(paddedZip.end(), zip.begin() + cdOffset, zip.end());
    std::size_t paddedCdOffset = cdOffset + pad;
    Bytes block = BuildSigningBlock(paddedZip, paddedCdOffset);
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

} // namespace Sharp::Functions
