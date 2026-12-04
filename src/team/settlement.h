#pragma once
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "core/characters.h"
#include "core/types.h"
#include "team/betting_round.h"

namespace pig {

struct SettleRecord {
    int32_t     gamblerId        = 0;
    std::string name;
    BetChoice   choice           = BetChoice::None;
    int64_t     betAmount        = 0;
    int32_t     lockedOddsTenths = 0;
    int64_t     payout           = 0;     // 赢=整数派彩, 输=0, 作废退款=betAmount
    bool        won              = false;
    bool        refunded         = false;
};

struct BattleTitle {
    std::string  mainTitle;
    std::string  subTitle;
    std::string  mvpName;
    PigCharacter mvpChar = CHAR_NONE;
};

struct CharStatEntry {
    int64_t wins      = 0;
    int64_t games     = 0;
    int64_t survivals = 0;
    int64_t kills     = 0;
    int64_t damage    = 0;
    int64_t rounds    = 0;
    int64_t cards     = 0;
};

struct TeamStatsData {
    int64_t redWins      = 0;
    int64_t blueWins     = 0;
    int64_t draws        = 0;
    int64_t totalMatches = 0;
    std::array<CharStatEntry, CHAR_COUNT> chars{}; // 0..12 全覆盖，1..12 为具名角色

    void clear();
    bool isSane() const;
};

enum class StatsLoadStatus : uint8_t {
    Ok = 0,
    CreatedFresh,
    LegacyBackedUpFresh,
    CorruptBackedUpFresh,
    IoError
};

struct StatsLoadReport {
    StatsLoadStatus status         = StatsLoadStatus::CreatedFresh;
    bool            legacyDetected = false;
    bool            legacyBackedUp = false;
    std::string     statsFilePath;
    std::string     backupPath;
    std::string     message;
};

class StatsStore {
public:
    StatsLoadReport load(const std::string& dataDir);
    bool            save(const std::string& dataDir) const;

    // 仅计入有效完成的 TeamBattle 对局；AbortedByStepCap 严禁计入胜率统计
    bool recordMatch(const MatchResult& result);

    const TeamStatsData& data() const { return data_; }
    TeamStatsData& mutableDataForTest() { return data_; }

    static std::string versionedFileName();

private:
    TeamStatsData data_{};
};

class SettlementManager {
public:
    // 统一按整数十分之一赔率结算：
    // - AbortedByStepCap: 全员标记 refunded=true, payout=betAmount（禁止进入正常派彩）
    // - isDraw: 仅 BetChoice::Draw 赢 5.0x（修复 B-15）
    // - Normal/RoundLimit: 胜方按 (stake * lockedOddsTenths) / 10 整数派彩
    static std::vector<SettleRecord> settleBets(const MatchResult& matchResult,
                                                const std::vector<BetRecord>& bets);

    // 使用真实 PlayerMatchStats 评选 MVP，并用独立 commentaryRng 生成趣味战报标题
    static BattleTitle generateTitle(const MatchResult& matchResult,
                                     const std::vector<std::string>& battleLog,
                                     std::mt19937_64& commentaryRng);
};

} // namespace pig
