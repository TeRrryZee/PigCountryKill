#pragma once
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/ai_interface.h"
#include "core/game_state.h"
#include "core/replay.h"
#include "core/rng.h"
#include "core/types.h"

namespace pig {

struct TerminalVerdict {
    MatchTermination termination = MatchTermination::Ongoing;
    bool             isDraw      = false;
    TeamId           winnerTeam  = TeamId::None;
    std::string      winnerLabel;
};

class GameEngine {
public:
    GameEngine();
    ~GameEngine() = default;

    GameEngine(const GameEngine&) = delete;
    GameEngine& operator=(const GameEngine&) = delete;
    GameEngine(GameEngine&&) noexcept = default;
    GameEngine& operator=(GameEngine&&) noexcept = default;

    // 策略管理（RAII unique_ptr，支持全体统一策略或按玩家槽位独立指定用于配对基准测试）
    void setDefaultPolicy(std::unique_ptr<IAIPolicy> policy);
    void setPlayerPolicy(PlayerId pid, std::unique_ptr<IAIPolicy> policy);
    void clearPlayerPolicies();

    // 初始化对局（经典模式或 5v5 团战统一入口）
    void initMatch(const MatchConfig& cfg);

    // 推进 1 个原子步骤（阶段流转或由当前玩家 AI 执行 1 步决策）
    CommandResult step();

    // 显式提交 1 条游戏命令（供外部控制器、回放器或单元测试直接驱动）
    // 非法命令返回 Rejected 且保证 GameState 逻辑哈希与关键字段 100% 不变
    CommandResult applyCommand(const GameCommand& cmd);

    // 只读查询与视图构建
    const GameState& state() const { return state_; }
    GameState& mutableStateForTest() { return state_; } // 仅限测试夹具构造特定局态
    RngSuite& rngSuiteForTest() { return rng_; }

    bool isGameOver() const { return state_.isGameOver(); }
    const MatchResult& result() const { return state_.result; }
    const ReplayLog& replayLog() const { return replay_; }

    GameSnapshot buildSnapshot() const;
    PlayerObservation buildObservation(PlayerId viewerId) const;

    // 共享纯规则静态查询（真实引擎与 AI 搜索共用，保证零语义漂移）
    static bool isAlly(const GameState& st, PlayerId a, PlayerId b);
    static int  computeDistance(const GameState& st, PlayerId a, PlayerId b);
    static int  attackRange(const GameState& st, PlayerId pid);
    static bool canTargetWithKill(const GameState& st, PlayerId from, PlayerId to, CardId cardId);
    static RejectReason validateCommand(const GameState& st, const GameCommand& cmd);
    static std::vector<GameCommand> listLegalPlayCommands(const GameState& st, PlayerId pid);
    static std::vector<GameCommand> listLegalResponses(const GameState& st, PlayerId responder,
                                                       const ResponseContext& ctx);
    static TerminalVerdict checkTerminal(const GameState& st);
    static bool validateTeamSlots(const GameState& st, std::string* error = nullptr);
    static bool validateCardIntegrity(const GameState& st, std::string* error = nullptr);

private:
    IAIPolicy* policyFor(PlayerId pid) const;
    void notifyPublicEvent(const GameEvent& ev);
    void emitEvent(std::vector<GameEvent>& out, EventType type, OptionalPlayerId actor,
                   OptionalPlayerId target, CardId cardId, int amount,
                   const std::string& skillTag, const std::string& text,
                   bool isFriendlySplash = false);

    // 回合推进
    void buildTeamTurnOrder();
    PlayerId nextAliveClassic(PlayerId now) const;
    void advanceToNextPlayer(std::vector<GameEvent>& events);
    void applyDeathReplaceIfNeeded(std::vector<GameEvent>& events);
    void finalizeIfTerminal(std::vector<GameEvent>& events);
    void abortByStepCap(std::vector<GameEvent>& events);
    void populateMatchResult();

    // 卡牌流转与响应
    std::optional<CardId> drawCardToHand(PlayerId pid, std::vector<GameEvent>& events);
    std::optional<CardId> drawJudgeCard(OptionalPlayerId subject, std::vector<GameEvent>& events);
    bool askWuxieChain(OptionalPlayerId startFrom, PlayerId subject, CardId triggerCard,
                       bool helpTarget, std::vector<GameEvent>& events);
    std::optional<CardId> askResponseCard(PlayerId responder, const ResponseContext& ctx,
                                          std::vector<GameEvent>& events);

    // 伤害、失去体力、濒死与阵亡
    void applyDamage(OptionalPlayerId source, PlayerId target, int baseDmg,
                     bool isFire, bool isThunder, bool isFriendlySplash,
                     std::vector<GameEvent>& events);
    void loseHp(PlayerId target, int amount, OptionalPlayerId source,
                std::vector<GameEvent>& events);
    void resolveDying(PlayerId dyingPid, OptionalPlayerId killer, std::vector<GameEvent>& events);
    void handlePlayerDeath(OptionalPlayerId killer, PlayerId dead, std::vector<GameEvent>& events);

    // 牌面结算（实现于 src/core/game_cards.cpp）
    ActionOutcome executePlayCard(const GameCommand& cmd, std::vector<GameEvent>& events);
    ActionOutcome resolveKill(PlayerId actor, PlayerId target, CardId cardId,
                              bool undodgeable, bool eePeachHeal,
                              std::vector<GameEvent>& events);
    ActionOutcome resolveDuel(PlayerId actor, PlayerId target, CardId cardId,
                              std::vector<GameEvent>& events);
    ActionOutcome resolveAreaSpell(PlayerId actor, char typeCode, CardId cardId,
                                   std::vector<GameEvent>& events);
    ActionOutcome resolveDismantle(PlayerId actor, PlayerId target, CardId cardId,
                                   std::vector<GameEvent>& events);
    ActionOutcome resolveSteal(PlayerId actor, PlayerId target, CardId cardId,
                               std::vector<GameEvent>& events);
    ActionOutcome resolveGarden(PlayerId actor, CardId cardId, std::vector<GameEvent>& events);
    ActionOutcome resolveCreateCards(PlayerId actor, CardId cardId, std::vector<GameEvent>& events);
    ActionOutcome resolveHarvest(PlayerId actor, CardId cardId, std::vector<GameEvent>& events);
    ActionOutcome resolveBorrowKnife(PlayerId actor, PlayerId target, OptionalPlayerId victim,
                                     CardId cardId, std::vector<GameEvent>& events);
    ActionOutcome resolveFireAttack(PlayerId actor, PlayerId target, CardId cardId,
                                    std::vector<GameEvent>& events);
    ActionOutcome resolveIronChain(PlayerId actor, PlayerId target1, PlayerId target2,
                                   CardId cardId, std::vector<GameEvent>& events);
    ActionOutcome resolveEquipment(PlayerId actor, CardId cardId, std::vector<GameEvent>& events);
    ActionOutcome resolveDelayedPlace(PlayerId actor, PlayerId target, CardId cardId,
                                      std::vector<GameEvent>& events);
    void processDelayedJudgements(PlayerId pid, std::vector<GameEvent>& events);

    // 12 角色技能钩子与主动技（实现于 src/core/game_skills.cpp）
    void onRoundStartSkills(std::vector<GameEvent>& events);
    void onTurnStartSkills(PlayerId pid, std::vector<GameEvent>& events);
    void onDrawPhaseSkills(PlayerId pid, int& drawCount, std::vector<GameEvent>& events);
    bool onTargetingSkills(OptionalPlayerId from, PlayerId to, CardId cardId, char effectiveType,
                           std::vector<GameEvent>& events);
    void onBeforeDamageSkills(OptionalPlayerId from, PlayerId to, int& dmg,
                              std::vector<GameEvent>& events);
    void onAfterDamageSkills(OptionalPlayerId from, PlayerId to, int dmg, bool eePeachHeal,
                             std::vector<GameEvent>& events);
    void onPlayerDyingSkill(OptionalPlayerId killer, PlayerId dead, std::vector<GameEvent>& events);
    void onTurnEndSkills(PlayerId pid, std::vector<GameEvent>& events);
    ActionOutcome executeUseSkill(const GameCommand& cmd, std::vector<GameEvent>& events);

    GameState state_;
    RngSuite  rng_;
    ReplayLog replay_;
    std::unique_ptr<IAIPolicy> defaultPolicy_;
    std::array<std::unique_ptr<IAIPolicy>, kMaxPlayers + 1> playerPolicies_;
};

} // namespace pig
