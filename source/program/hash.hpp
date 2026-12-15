#pragma once

#include <cstdint>

namespace kc {
    // murmur3_32 with seed 0, as the game hashes flag, node class and screen names
    constexpr uint32_t Hash(const char* s) {
        constexpr uint32_t c1 = 0xcc9e2d51, c2 = 0x1b873593;
        uint32_t h = 0, len = 0;
        auto mix = [](uint32_t k) {
            k *= c1;
            k = (k << 15) | (k >> 17);
            return k * c2;
        };
        for (; s[len] && s[len + 1] && s[len + 2] && s[len + 3]; len += 4) {
            const uint32_t k = uint8_t(s[len]) | uint8_t(s[len + 1]) << 8 | uint8_t(s[len + 2]) << 16 | uint32_t(uint8_t(s[len + 3])) << 24;
            h ^= mix(k);
            h = (h << 13) | (h >> 19);
            h = h * 5 + 0xe6546b64;
        }
        uint32_t tail = 0, n = 0;
        for (; s[len + n]; n++) tail |= uint32_t(uint8_t(s[len + n])) << (8 * n);
        if (n) h ^= mix(tail);
        h ^= len + n;
        h ^= h >> 16;
        h *= 0x85ebca6b;
        h ^= h >> 13;
        h *= 0xc2b2ae35;
        h ^= h >> 16;
        return h;
    }
}
