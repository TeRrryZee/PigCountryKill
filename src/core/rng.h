#pragma once
#include <array>
#include <cstdint>
#include <random>
#include <sstream>
#include <string>
#include <utility>

namespace pig {

constexpr uint64_t kRngDomainGame       = 0x47414D4500000001ULL;
constexpr uint64_t kRngDomainAiPlayer   = 0x4149504C00000002ULL;
constexpr uint64_t kRngDomainBetSetup   = 0x4245545300000003ULL;
constexpr uint64_t kRngDomainGambler    = 0x47414D4200000004ULL;
constexpr uint64_t kRngDomainCommentary = 0x434F4D4D00000005ULL;

constexpr size_t kMaxPlayers  = 10;
constexpr size_t kMaxGamblers = 12;

inline uint64_t splitMix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

inline uint64_t deriveSubSeed(uint64_t masterSeed, uint64_t domainTag, uint64_t instanceIndex = 0) {
    uint64_t s = splitMix64(masterSeed ^ domainTag);
    s = splitMix64(s ^ (instanceIndex * 0xD6E8FEB86659FD93ULL + 0xA0761D6478BD642FULL));
    return s;
}

// 跨编译器(MSVC / MinGW libstdc++)完全一致的无偏随机索引 [0, bound)
inline uint64_t randBounded(std::mt19937_64& rng, uint64_t bound) {
    if (bound <= 1) return 0;
    const uint64_t threshold = (0ULL - bound) % bound;
    for (;;) {
        const uint64_t r = rng();
        if (r >= threshold) return r % bound;
    }
}

inline int randRangeInt(std::mt19937_64& rng, int lo, int hi) {
    if (hi <= lo) return lo;
    const uint64_t span = static_cast<uint64_t>(hi - lo) + 1ULL;
    return lo + static_cast<int>(randBounded(rng, span));
}

template <typename Container>
inline void deterministicShuffle(std::mt19937_64& rng, Container& c) {
    const size_t n = c.size();
    if (n <= 1) return;
    for (size_t i = n - 1; i > 0; --i) {
        const size_t j = static_cast<size_t>(randBounded(rng, i + 1));
        std::swap(c[i], c[j]);
    }
}

inline std::string serializeRngState(const std::mt19937_64& rng) {
    std::ostringstream oss;
    oss << rng;
    return oss.str();
}

struct RngSuite {
    uint64_t masterSeed = 0;
    std::mt19937_64 gameRng;
    std::array<std::mt19937_64, kMaxPlayers + 1> aiPlayerRng; // 1..10
    std::mt19937_64 bettingSetupRng;
    std::array<std::mt19937_64, kMaxGamblers> gamblerRng;     // 0..11
    std::mt19937_64 commentaryRng;

    explicit RngSuite(uint64_t seed = 0x20260518ULL) { reseed(seed); }

    void reseed(uint64_t seed) {
        masterSeed = seed;
        gameRng.seed(deriveSubSeed(seed, kRngDomainGame, 0));
        for (size_t pid = 0; pid <= kMaxPlayers; ++pid) {
            aiPlayerRng[pid].seed(deriveSubSeed(seed, kRngDomainAiPlayer, pid));
        }
        bettingSetupRng.seed(deriveSubSeed(seed, kRngDomainBetSetup, 0));
        for (size_t g = 0; g < kMaxGamblers; ++g) {
            gamblerRng[g].seed(deriveSubSeed(seed, kRngDomainGambler, g));
        }
        commentaryRng.seed(deriveSubSeed(seed, kRngDomainCommentary, 0));
    }
};

} // namespace pig
