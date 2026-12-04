#include "team/betting_system.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

#include "core/rng.h"

namespace pig {

CharacterPowerTable CharacterPowerTable::legacyFormula() {
    CharacterPowerTable t{};
    for (int i = 0; i < CHAR_COUNT; ++i) {
        const CharacterDef& d = charDef(static_cast<PigCharacter>(i));
        t.score[i] = d.baseHp + d.skillCount * 2 - d.negLockCount * 3;
    }
    return t;
}

CharacterPowerTable CharacterPowerTable::calibrated() {
    // 基于 RULESET_VERSION=2 独立 1000 局 5v5 实测胜率校准（seeds 800001..801000）：
    // 导员猪(74.6%)显著上调至 11，困困猪(41.3%)/脆皮猪(43.5%)/轻重猪(45.8%)按实测下调，
    // 独立验证集 OOS Brier Score 显著优于旧公式且 Pearson r 提升约 2.9x。
    CharacterPowerTable t{};
    t.score = {
        4,  // CHAR_NONE      (原版猪将 45.4%)
        3,  // CHAR_CUIPI     (脆皮猪   43.5%)
        6,  // CHAR_TIANYU    (舔芋猪   53.4%)
        5,  // CHAR_QIMO      (期末猪   48.4%)
        11, // CHAR_DAOYUAN   (导员猪   74.6%)
        4,  // CHAR_YUQIU     (羽球猪   44.9%)
        4,  // CHAR_QINGZHONG (轻重猪   45.8%)
        4,  // CHAR_JIAHAO    (嘉豪猪   46.6%)
        6,  // CHAR_JIAXIN    (嘉欣猪   54.3%)
        3,  // CHAR_KUNKUN    (困困猪   41.3%)
        5,  // CHAR_EE        (饿饿猪   48.2%)
        5,  // CHAR_ZAOBA     (早八猪   51.7%)
        5   // CHAR_DAGONG    (打工猪   52.0%)
    };
    return t;
}

OddsCalculator::OddsCalculator() = default;

int OddsCalculator::computeTeamPower(const std::array<PigCharacter, 5>& team,
                                     const CharacterPowerTable& table) {
    int power = 0;
    for (PigCharacter c : team) {
        const size_t idx = static_cast<size_t>(c);
        power += (idx < CHAR_COUNT) ? table.score[idx] : table.score[0];
    }
    return power;
}

void OddsCalculator::calculate(const std::array<PigCharacter, 5>& red,
                               const std::array<PigCharacter, 5>& blue,
                               const CharacterPowerTable* powerTable) {
    const CharacterPowerTable table = powerTable ? *powerTable : CharacterPowerTable::calibrated();
    redPower_  = computeTeamPower(red, table);
    bluePower_ = computeTeamPower(blue, table);

    // 战力差 1 点 = 0.1 赔率浮动（即整数十分之一单位 = 1）
    const int32_t diffTenths = static_cast<int32_t>(std::abs(redPower_ - bluePower_));

    int32_t redBase  = kBaseOddsTenths + ((redPower_ < bluePower_) ? diffTenths : -diffTenths);
    int32_t blueBase = kBaseOddsTenths + ((bluePower_ < redPower_) ? diffTenths : -diffTenths);

    redInitTenths_  = std::clamp(redBase,  kMinOddsTenths, kMaxOddsTenths);
    blueInitTenths_ = std::clamp(blueBase, kMinOddsTenths, kMaxOddsTenths);
    redOddsTenths_  = redInitTenths_;
    blueOddsTenths_ = blueInitTenths_;
    redPool_        = 0;
    bluePool_       = 0;
}

void OddsCalculator::updateOdds(int64_t redTotalBet, int64_t blueTotalBet) {
    redPool_  = std::max<int64_t>(0, redTotalBet);
    bluePool_ = std::max<int64_t>(0, blueTotalBet);

    const int64_t denom = redPool_ + bluePool_ + 2LL * kSmoothingPool;
    if (denom <= 0) {
        redOddsTenths_  = redInitTenths_;
        blueOddsTenths_ = blueInitTenths_;
        return;
    }

    // 纯整数四舍五入: newOddsT = round(initT * (denom + oppPool - selfPool) / denom)
    // 因为 denom + oppPool - selfPool = 2 * oppPool + 2 * kSmoothingPool > 0，分子恒为正
    auto calcSide = [denom](int32_t initT, int64_t selfPool, int64_t oppPool) -> int32_t {
        const int64_t factorNum = denom + (oppPool - selfPool); // 2 * (oppPool + S0) > 0
        // 避免超巨奖池下的 int64 溢出：按比例缩放（奖池 <= 1e14 时直接精确计算）
        int64_t scaledNum = factorNum;
        int64_t scaledDen = denom;
        while (scaledNum > (std::numeric_limits<int64_t>::max() / 64LL) && scaledDen > 2LL) {
            scaledNum >>= 1;
            scaledDen >>= 1;
        }
        const int64_t num = static_cast<int64_t>(initT) * scaledNum;
        const int64_t rounded = (num + scaledDen / 2LL) / scaledDen;
        return static_cast<int32_t>(
            std::clamp<int64_t>(rounded, kMinOddsTenths, kMaxOddsTenths));
    };

    redOddsTenths_  = calcSide(redInitTenths_,  redPool_, bluePool_);
    blueOddsTenths_ = calcSide(blueInitTenths_, bluePool_, redPool_);
}

int32_t OddsCalculator::oddsTenthsFor(BetChoice choice) const {
    switch (choice) {
        case BetChoice::Red:  return redOddsTenths_;
        case BetChoice::Blue: return blueOddsTenths_;
        case BetChoice::Draw: return kDrawOddsTenths;
        default:              return 0;
    }
}

double OddsCalculator::impliedRedWinProb() const {
    const double sum = static_cast<double>(redOddsTenths_ + blueOddsTenths_);
    if (sum <= 0.0) return 0.5;
    // 赔率越低隐含胜率越高: p_red = (1/redOdds) / (1/redOdds + 1/blueOdds) = blueOdds / (redOdds + blueOdds)
    return static_cast<double>(blueOddsTenths_) / sum;
}

int64_t OddsCalculator::computePayout(int64_t stake, int32_t oddsTenths) {
    if (stake <= 0 || oddsTenths < 10) return 0;
    const int64_t odds = static_cast<int64_t>(oddsTenths);
    const int64_t maxBeforeCap = (kMaxPayoutCap * 10LL) / odds;
    if (stake > maxBeforeCap) {
        return kMaxPayoutCap;
    }
    const int64_t raw = (stake * odds) / 10LL;
    return std::min(raw, kMaxPayoutCap);
}

int64_t OddsCalculator::maxAllowedStake(int64_t currentBalance, int32_t oddsTenths) {
    if (currentBalance < kMinStake || oddsTenths < kMinOddsTenths) return 0;
    if (currentBalance >= kMaxBalance) return 0;

    int64_t limit = currentBalance;

    // 约束 1: payout <= kMaxPayoutCap => stake <= (kMaxPayoutCap * 10) / oddsTenths
    const int64_t payoutLimit = (kMaxPayoutCap * 10LL) / static_cast<int64_t>(oddsTenths);
    limit = std::min(limit, payoutLimit);

    // 约束 2: 赢后余额 (currentBalance - stake + payout) <= kMaxBalance
    // 净盈利 = floor(stake * oddsTenths / 10) - stake <= floor(stake * (oddsTenths - 10) / 10)
    const int64_t headroom = kMaxBalance - currentBalance;
    const int64_t netMultTenths = static_cast<int64_t>(oddsTenths - 10);
    if (netMultTenths > 0) {
        const int64_t maxHeadroomBeforeOverflow = std::numeric_limits<int64_t>::max() / 10LL;
        if (headroom <= maxHeadroomBeforeOverflow) {
            const int64_t balanceLimit = (headroom * 10LL) / netMultTenths;
            limit = std::min(limit, balanceLimit);
        }
    }

    if (limit < kMinStake) return 0;
    return limit;
}

void CharacterPicker::pick(std::mt19937_64& setupRng,
                           std::array<PigCharacter, 5>& outRed,
                           std::array<PigCharacter, 5>& outBlue,
                           const CharacterPowerTable* powerTable) {
    std::array<PigCharacter, CHAR_COUNT> pool{};
    for (int i = 0; i < CHAR_COUNT; ++i) {
        pool[static_cast<size_t>(i)] = static_cast<PigCharacter>(i);
    }
    deterministicShuffle(setupRng, pool);

    std::array<PigCharacter, 10> chosen{};
    for (size_t i = 0; i < 10; ++i) {
        chosen[i] = pool[i];
    }
    deterministicShuffle(setupRng, chosen);

    for (size_t i = 0; i < 5; ++i) {
        outRed[i]  = chosen[i];
        outBlue[i] = chosen[i + 5];
    }
    odds_.calculate(outRed, outBlue, powerTable);
}

} // namespace pig
