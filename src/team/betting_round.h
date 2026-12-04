#pragma once
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "core/characters.h"
#include "core/rng.h"
#include "team/betting_system.h"

namespace pig {

enum class GamblerType : uint8_t {
    Normal   = 0,
    Xueba    = 1,  // 学霸
    Xuezha   = 2,  // 学渣
    HR       = 3,  // 资深HR
    Suguan   = 4,  // 宿管大叔
    Fudao    = 5,  // 辅导员
    Moyu     = 6,  // 摸鱼学大师
    Leziren  = 7,  // 乐子人
    Panguan  = 8,  // 赛博判官
    Xuanxue  = 9,  // 玄学博主
    Cuicui   = 10, // 脆脆鲨
    Xiaozu   = 11, // 小组作业搭子
    Xuezhang = 12  // 毕业学长
};

constexpr double kBettingWindowSec    = 50.0;
constexpr double kAiGamblerCutoffSec  = 40.0;

struct BetRecord {
    int32_t     gamblerId        = 0;  // 0=玩家, 1..12=AI赌徒出场序号
    int32_t     gamblerSlot      = -1; // -1=玩家, 0..11=AI赌徒独立RNG槽位
    GamblerType type             = GamblerType::Normal;
    BetChoice   choice           = BetChoice::None;
    int64_t     amount           = 0;
    int32_t     lockedOddsTenths = 0;  // 下注瞬间锁定的整数十分之一赔率
    std::string name;
    std::string danmaku;
};

struct DanmakuMsg {
    double      timestamp = 0.0;
    std::string speaker;
    std::string text;
    int32_t     gamblerId = 0;
    BetChoice   choice    = BetChoice::None;
};

struct ScheduledGambler {
    int32_t     slot          = 0; // 0..11 绑定 gamblerRng[slot]
    GamblerType type          = GamblerType::Normal;
    double      appearTimeSec = 0.0;
};

class BettingRound {
public:
    BettingRound();

    // 初始化一轮 50 秒下注阶段：使用 masterSeed 派生独立 bettingSetupRng 与 12 路 gamblerRng[0..11]
    void startRound(const std::array<PigCharacter, 5>& red,
                    const std::array<PigCharacter, 5>& blue,
                    uint64_t masterSeed,
                    const CharacterPowerTable* powerTable = nullptr);

    // 推进下注时间轴（由外部 steady_clock 传入真实 elapsedSec，0..50s）
    // 返回 true 表示下注窗口仍在开放，false 表示已封盘结束
    bool tick(double elapsedSec,
              std::vector<DanmakuMsg>& outDanmaku,
              std::vector<BetRecord>&  outNewBets);

    // 提前封盘（如玩家点击“立即开战”）
    void finishEarly();

    // 记录已通过 WalletJournal::lockBet 校验并落盘的玩家投注（不持有影子余额）
    bool recordLockedPlayerBet(BetChoice choice, int64_t amount, int32_t lockedOddsTenths);

    // 查询
    const OddsCalculator& odds() const { return odds_; }
    const std::vector<BetRecord>& allBets() const { return bets_; }
    const std::vector<DanmakuMsg>& allDanmaku() const { return allDanmaku_; }
    const std::vector<ScheduledGambler>& schedule() const { return schedule_; }

    int64_t totalRedBets() const;
    int64_t totalBlueBets() const;
    int64_t totalDrawBets() const;

    bool   isOpenForPlayerBet() const { return !finished_ && !playerBetPlaced_; }
    bool   hasPlayerBet()       const { return playerBetPlaced_; }
    bool   isFinished()         const { return finished_; }
    double elapsedSec()         const { return elapsedSec_; }
    double remainingSec()       const;

    const BetRecord* playerBetRecord() const;

    // 测试/诊断用：查看各赌徒独立 RNG 状态
    const std::mt19937_64& gamblerRngForTest(size_t slot) const { return gamblerRng_[slot]; }
    std::mt19937_64& mutableGamblerRngForTest(size_t slot) { return gamblerRng_[slot]; }

private:
    BetRecord makeGamblerBet(int32_t gamblerId, const ScheduledGambler& sg);
    BetRecord makeNormalBet(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betXueba(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betXuezha(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betHR(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betSuguan(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betFudao(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betMoyu(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betLeziren(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betPanguan(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betXuanxue(int32_t id, int32_t slot, double scheduledSec, std::mt19937_64& rng);
    BetRecord betCuicui(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betXiaozu(int32_t id, int32_t slot, std::mt19937_64& rng);
    BetRecord betXuezhang(int32_t id, int32_t slot, std::mt19937_64& rng);

    static int quickPower(const std::array<PigCharacter, 5>& team);
    static bool hasChar(const std::array<PigCharacter, 5>& team, PigCharacter c);

    std::array<PigCharacter, 5> redTeam_{};
    std::array<PigCharacter, 5> blueTeam_{};
    OddsCalculator odds_;

    std::mt19937_64 setupRng_;
    std::array<std::mt19937_64, kMaxGamblers> gamblerRng_{};

    std::vector<ScheduledGambler> schedule_;
    size_t nextScheduleIdx_ = 0;

    std::vector<BetRecord>  bets_;
    std::vector<DanmakuMsg> allDanmaku_;
    int32_t playerBetIndex_ = -1;

    double elapsedSec_      = 0.0;
    bool   finished_        = false;
    bool   playerBetPlaced_ = false;
};

} // namespace pig
