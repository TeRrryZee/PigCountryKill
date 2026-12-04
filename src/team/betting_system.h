#pragma once
#include <array>
#include <cstdint>
#include <random>

#include "core/characters.h"
#include "core/types.h"

namespace pig {

constexpr int32_t kMinOddsTenths   = 11;             // 1.1x
constexpr int32_t kMaxOddsTenths   = 45;             // 4.5x
constexpr int32_t kBaseOddsTenths  = 18;             // 1.8x
constexpr int32_t kDrawOddsTenths  = 50;             // 5.0x 固定
constexpr int64_t kSmoothingPool   = 5000LL;         // 奖池平滑项 S0
constexpr int64_t kDefaultBalance  = 10000LL;        // 新玩家初始猪猪币
constexpr int64_t kMinStake        = 100LL;          // 单注最低额
constexpr int64_t kMaxPayoutCap    = 50000000LL;     // 单注最高派彩上限
constexpr int64_t kMaxBalance      = 1000000000LL;   // 账户最高余额上限
constexpr int64_t kReliefThreshold = 100LL;          // 破产救济豆触发余额阈值 (<100)
constexpr int64_t kReliefGrant     = 2000LL;         // 每次救济发放额
constexpr int32_t kMaxDailyRelief  = 3;              // 每日最多领取次数

enum class BetChoice : uint8_t {
    None = 0,
    Red  = 1,
    Blue = 2,
    Draw = 3
};

inline const char* betChoiceName(BetChoice c) {
    switch (c) {
        case BetChoice::Red:  return "红队胜";
        case BetChoice::Blue: return "蓝队胜";
        case BetChoice::Draw: return "平局";
        default:              return "未押注";
    }
}

struct CharacterPowerTable {
    std::array<int, CHAR_COUNT> score{};

    // 承接 斗猪猪模式开发需求.txt:53 的原始战力公式: baseHp + 2*skillCount - 3*negLockCount
    static CharacterPowerTable legacyFormula();

    // 基于 RULESET_VERSION=2 千局实测胜率校准后的战力表（由 tests/test_odds_calibration 验证）
    static CharacterPowerTable calibrated();
};

class OddsCalculator {
public:
    OddsCalculator();

    void calculate(const std::array<PigCharacter, 5>& red,
                   const std::array<PigCharacter, 5>& blue,
                   const CharacterPowerTable* powerTable = nullptr);

    void updateOdds(int64_t redTotalBet, int64_t blueTotalBet);

    int32_t redOddsTenths()  const { return redOddsTenths_; }
    int32_t blueOddsTenths() const { return blueOddsTenths_; }
    int32_t drawOddsTenths() const { return kDrawOddsTenths; }
    int32_t redInitTenths()  const { return redInitTenths_; }
    int32_t blueInitTenths() const { return blueInitTenths_; }

    int32_t oddsTenthsFor(BetChoice choice) const;

    // 仅用于 UI 展示与诊断；全部交易结算严禁使用浮点，一律调用 computePayout()
    double redOddsDisplay()  const { return static_cast<double>(redOddsTenths_) / 10.0; }
    double blueOddsDisplay() const { return static_cast<double>(blueOddsTenths_) / 10.0; }
    double drawOddsDisplay() const { return static_cast<double>(kDrawOddsTenths) / 10.0; }

    int     redPower()  const { return redPower_; }
    int     bluePower() const { return bluePower_; }
    int64_t totalPool() const { return redPool_ + bluePool_; }

    // 供校准评估用的隐含红队胜率（去除抽水归一化: p_red = blueOdds / (redOdds + blueOdds)）
    double impliedRedWinProb() const;

    // 纯整数派彩计算（向下取整，含单注上限与防溢出保护）
    static int64_t computePayout(int64_t stake, int32_t oddsTenths);

    // 锁单前计算允许的最大下注额，确保锁单后 100% 全额承兑且不突破 kMaxPayoutCap 与 kMaxBalance
    static int64_t maxAllowedStake(int64_t currentBalance, int32_t oddsTenths);

private:
    static int computeTeamPower(const std::array<PigCharacter, 5>& team,
                                const CharacterPowerTable& table);

    int32_t redOddsTenths_  = kBaseOddsTenths;
    int32_t blueOddsTenths_ = kBaseOddsTenths;
    int32_t redInitTenths_  = kBaseOddsTenths;
    int32_t blueInitTenths_ = kBaseOddsTenths;
    int     redPower_       = 0;
    int     bluePower_      = 0;
    int64_t redPool_        = 0;
    int64_t bluePool_       = 0;
};

class CharacterPicker {
public:
    // 使用独立的 bettingSetupRng 从 13 角色池不重复抽取 10 名分红蓝两队，并计算初始赔率
    void pick(std::mt19937_64& setupRng,
              std::array<PigCharacter, 5>& outRed,
              std::array<PigCharacter, 5>& outBlue,
              const CharacterPowerTable* powerTable = nullptr);

    const OddsCalculator& odds() const { return odds_; }

private:
    OddsCalculator odds_;
};

} // namespace pig
