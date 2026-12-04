#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "ai/ai_engine.h"
#include "core/game_engine.h"
#include "core/rng.h"
#include "core/types.h"
#include "team/betting_round.h"
#include "team/betting_system.h"
#include "team/commentary.h"
#include "team/settlement.h"
#include "team/wallet_journal.h"

namespace pig {

enum class TeamSessionPhase : uint8_t {
    Idle     = 0,
    Betting  = 1,
    Fighting = 2,
    Settled  = 3
};

struct PlayerBetOutcome {
    TxStatus status           = TxStatus::Ok;
    uint64_t txId             = 0;
    int32_t  lockedOddsTenths = 0;
    std::string message;
};

struct MatchFinalizationReport {
    bool                      alreadyFinalized = false;
    bool                      abortedByStepCap = false;
    bool                      statsRecorded    = false;
    TxStatus                  walletTxStatus   = TxStatus::Ok;
    int64_t                   playerPayout     = 0;
    bool                      playerWon        = false;
    bool                      playerRefunded   = false;
    BattleTitle               title;
    std::vector<SettleRecord> settleRecords;
};

// 5v5 斗猪猪大厅会话控制器（RAII 管理 AI 策略，无裸 AIBrain*，严格单向接入 WAL 与 StatsStore）
class TeamBattleSession {
public:
    TeamBattleSession();
    ~TeamBattleSession() = default;

    TeamBattleSession(const TeamBattleSession&) = delete;
    TeamBattleSession& operator=(const TeamBattleSession&) = delete;

    // 准备一场新 5v5 对局：抽 10 将、算初始赔率、开启 50 秒下注阶段、预初始化 GameEngine
    void prepareMatch(uint64_t matchId,
                      uint64_t masterSeed,
                      AIPolicyKind aiKind = AIPolicyKind::TeamAlphaBeta,
                      const CharacterPowerTable* powerTable = nullptr,
                      bool deterministicSearch = true,
                      bool recordReplay = false);

    // 推进下注阶段倒计时（外部 steady_clock 提供 elapsedSec）；封盘后自动切入 Fighting
    bool tickBetting(double elapsedSec,
                     std::vector<DanmakuMsg>& outDanmaku,
                     std::vector<BetRecord>&  outNewBets);

    // 提前封盘并立刻进入 Fighting 阶段
    void finishBettingEarly();

    // 玩家下单（先通过 WalletJournal::lockBet 落盘 Flush，成功后才写入 BettingRound）
    PlayerBetOutcome placePlayerBet(WalletJournal& wallet, BetChoice choice, int64_t stake);

    // 模式切换/中途重开时，若存在未结算锁单，原子退还本金
    TxStatus abortAndRefundIfLocked(WalletJournal& wallet, RefundReason reason);

    // 战斗推进 1 步，生成隔离 commentaryRng 的趣味直播文案
    CommandResult stepBattle(std::vector<std::string>* outNewCommentary = nullptr);

    // 战斗结束后结算派彩 / 步数熔断退款 / 更新版本化统计 / 生成趣味标题（幂等）
    MatchFinalizationReport finalizeMatch(WalletJournal& wallet,
                                          StatsStore& statsStore,
                                          const std::string& dataDir);

    // 只读访问
    TeamSessionPhase phase()      const { return phase_; }
    uint64_t         matchId()    const { return matchId_; }
    uint64_t         masterSeed() const { return masterSeed_; }
    const std::array<PigCharacter, 5>& redLineup()  const { return redLineup_; }
    const std::array<PigCharacter, 5>& blueLineup() const { return blueLineup_; }

    const BettingRound& betting() const { return betting_; }
    const GameEngine&   engine()  const { return engine_; }
    GameEngine&         mutableEngineForTest() { return engine_; }

    GameSnapshot buildSnapshot() const { return engine_.buildSnapshot(); }
    const std::vector<std::string>& liveCommentary() const { return commentaryLog_; }
    const MatchFinalizationReport&  lastFinalization() const { return lastReport_; }

private:
    uint64_t                    matchId_    = 0;
    uint64_t                    masterSeed_ = 0;
    TeamSessionPhase            phase_      = TeamSessionPhase::Idle;
    bool                        finalized_  = false;
    std::array<PigCharacter, 5> redLineup_{};
    std::array<PigCharacter, 5> blueLineup_{};

    CharacterPicker             picker_;
    BettingRound                betting_;
    GameEngine                  engine_;
    BattleCommentary            commentary_;
    std::mt19937_64             commentaryRng_;
    std::vector<std::string>    commentaryLog_;
    MatchFinalizationReport     lastReport_;
};

} // namespace pig
