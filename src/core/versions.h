#pragma once
#include <cstdint>

namespace pig {

constexpr const char* APP_VERSION           = "v2.0";
constexpr uint32_t    RULESET_VERSION       = 2;
constexpr uint32_t    REPLAY_SCHEMA_VERSION = 1;
constexpr uint32_t    RNG_ALGO_VERSION      = 1;
constexpr uint32_t    STATS_SCHEMA_VERSION  = 2;
constexpr uint32_t    WALLET_SCHEMA_VERSION = 1;
constexpr uint32_t    SAVE_SCHEMA_VERSION   = 1;
constexpr const char* RNG_ALGO_NAME         = "splitmix64-mt19937_64-v1";

} // namespace pig
