#include "save_cipher.h"
#include <array>
#include <cstdint>
#include <cstring>
#include "archive.h"

namespace pitwall {
namespace {
using Block = std::array<uint8_t, 16>;
uint8_t twice(uint8_t v) { return uint8_t(v << 1 ^ (v & 0x80 ? 0x1B : 0)); }
uint8_t times(uint8_t a, int b) { uint8_t r = 0; for (; b; b >>= 1, a = twice(a)) if (b & 1) r ^= a; return r; }

struct Tables {
    std::array<uint8_t, 256> box{}, back{}, x9{}, x11{}, x13{}, x14{};
    Tables() {
        // The S-box from its definition: the inverse in GF(2^8) and an affine step.
        uint8_t p = 1, q = 1;
        do {
            p = uint8_t(p ^ twice(p));
            q ^= uint8_t(q << 1); q ^= uint8_t(q << 2); q ^= uint8_t(q << 4); if (q & 0x80) q ^= 0x09;
            const auto rot = [&](int n) { return uint8_t(q << n | q >> (8 - n)); };
            box[p] = uint8_t(q ^ rot(1) ^ rot(2) ^ rot(3) ^ rot(4) ^ 0x63);
        } while (p != 1);
        box[0] = 0x63;
        for (int i = 0; i < 256; ++i) { back[box[size_t(i)]] = uint8_t(i); const uint8_t v = uint8_t(i); x9[v] = times(v, 9); x11[v] = times(v, 11); x13[v] = times(v, 13); x14[v] = times(v, 14); }
    }
};
constexpr uint8_t kKey[32] = {0x2a, 0x5f, 0xcb, 0x17, 0x91, 0xd2, 0x2f, 0xb6, 0x02, 0x45, 0xb3, 0xd8, 0x36, 0x9e, 0xd0, 0xb2,
                              0xc2, 0x73, 0x71, 0x56, 0x3f, 0xbf, 0x1f, 0x3c, 0x9e, 0xdf, 0x6b, 0x11, 0x82, 0x5a, 0x5d, 0x0a};
constexpr size_t kHead = 4 + 32 + 16 + 4;            // mark, HMAC, first block, size of the contents
constexpr size_t kMaxSave = 512u << 20;
}

std::string aesDecryptCbc(const std::string& data, const std::string& key, const std::string& iv) {
    static const Tables t;
    std::array<Block, 15> round{};
    auto* w = reinterpret_cast<uint8_t*>(round.data());
    std::memcpy(w, key.data(), 32);
    uint8_t rc = 1;
    for (size_t i = 32; i < 240; i += 4) {
        uint8_t v[4]; std::memcpy(v, w + i - 4, 4);
        if (i % 32 == 0) { const uint8_t f = v[0]; v[0] = uint8_t(t.box[v[1]] ^ rc); v[1] = t.box[v[2]]; v[2] = t.box[v[3]]; v[3] = t.box[f]; rc = twice(rc); }
        else if (i % 32 == 16) for (auto& b : v) b = t.box[b];
        for (size_t k = 0; k < 4; ++k) w[i + k] = uint8_t(w[i + k - 32] ^ v[k]);
    }
    std::string out(data.size() / 16 * 16, '\0');
    Block before; std::memcpy(before.data(), iv.data(), 16);
    for (size_t at = 0; at < out.size(); at += 16) {
        Block s, coded; std::memcpy(coded.data(), data.data() + at, 16); s = coded;
        for (size_t i = 0; i < 16; ++i) s[i] ^= round[14][i];
        for (size_t r = 14; r--;) {
            Block m;
            for (size_t c = 0; c < 4; ++c) for (size_t k = 0; k < 4; ++k) m[(c + k) % 4 * 4 + k] = t.back[s[c * 4 + k]];
            for (size_t i = 0; i < 16; ++i) m[i] ^= round[r][i];
            if (r) for (size_t c = 0; c < 16; c += 4) {
                const uint8_t a = m[c], b = m[c + 1], d = m[c + 2], e = m[c + 3];
                m[c] = t.x14[a] ^ t.x11[b] ^ t.x13[d] ^ t.x9[e]; m[c + 1] = t.x9[a] ^ t.x14[b] ^ t.x11[d] ^ t.x13[e];
                m[c + 2] = t.x13[a] ^ t.x9[b] ^ t.x14[d] ^ t.x11[e]; m[c + 3] = t.x11[a] ^ t.x13[b] ^ t.x9[d] ^ t.x14[e];
            }
            s = m;
        }
        for (size_t i = 0; i < 16; ++i) out[at + i] = char(s[i] ^ before[i]);
        before = coded;
    }
    return out;
}

bool isWrappedSave(const std::string& d) { return d.size() > kHead && d.compare(0, 4, "ScsC") == 0; }

std::optional<std::string> unwrapSave(const std::string& d) {
    if (!isWrappedSave(d) || (d.size() - kHead) % 16) return std::nullopt;
    uint32_t size; std::memcpy(&size, d.data() + kHead - 4, 4);
    if (size > kMaxSave) return std::nullopt;
    std::string packed = aesDecryptCbc(d.substr(kHead), std::string(reinterpret_cast<const char*>(kKey), 32), d.substr(36, 16));
    // The last block is filled up; the zlib stream ends before that.
    const uint8_t fill = packed.empty() ? 0 : uint8_t(packed.back());
    if (fill && fill <= 16) packed.resize(packed.size() - fill);
    auto out = inflateZlib(packed, size);
    return out && out->size() == size ? out : std::nullopt;
}
}
