#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/ai_interface.h"
#include "core/types.h"
#include "core/versions.h"

namespace pig {

struct ReplayHeader {
    uint32_t     rulesetVersion      = RULESET_VERSION;
    uint32_t     replaySchemaVersion = REPLAY_SCHEMA_VERSION;
    uint32_t     rngAlgoVersion      = RNG_ALGO_VERSION;
    std::string  rngAlgoName         = RNG_ALGO_NAME;
    std::string  aiPolicyName        = "Heuristic";
    uint32_t     aiPolicyVersion     = 1;
    SearchBudget searchBudget{};
    uint64_t     matchId             = 0;
    MatchMode    mode                = MatchMode::Classic;
    uint64_t     masterSeed          = 0;
    uint64_t     gameSubSeed         = 0;
    int          playerCount         = 0;
    int          maxRounds           = 60;
    std::vector<PigCharacter> initialCharacters;
    std::vector<Identity>     initialIdentities;
    std::vector<TeamId>       initialTeams;
};

struct ReplayCommandEntry {
    int         stepIndex   = 0;
    GameCommand command{};
    bool        hitTimeFuse = false;
};

struct ReplayFooter {
    MatchTermination termination    = MatchTermination::Ongoing;
    bool             isDraw         = false;
    TeamId           winnerTeam     = TeamId::None;
    std::string      winnerLabel;
    int              roundsPlayed   = 0;
    int              totalSteps     = 0;
    uint64_t         finalStateHash = 0;
};

struct ReplayLog {
    ReplayHeader                    header{};
    std::vector<ReplayCommandEntry> commands;
    ReplayFooter                    footer{};

    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    static bool loadFromFile(const std::string& path, ReplayLog& outLog, std::string* error = nullptr);
};

} // namespace pig
