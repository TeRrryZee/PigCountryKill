#pragma once
#include <array>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "ai/prob_model.h"
#include "core/ai_interface.h"
#include "core/game_engine.h"
#include "core/types.h"

namespace pig {

// 轻量级仅基于 PlayerObservation 构造的模拟状态（供搜索与差分测试使用，绝不含隐藏手牌）
struct SimPlayer {
    PlayerId         id              = kNoPlayer;
    TeamId           team            = TeamId::None;
    int              teamSlot        = 0;
    PigCharacter     character       = CHAR_NONE;
    bool             alive           = false;
    bool             flipped         = false;
    int              hp              = 0;
    int              maxHp           = 0;
    int              unknownHandCount = 0;
    CardId           weapon          = kNoCard;
    CardId           armor           = kNoCard;
    CardId           mountP1         = kNoCard;
    CardId           mountM1         = kNoCard;
    CardId           delayed         = kNoCard;
    bool             wineBuff        = false;
    bool             cannotKill      = false;
    OptionalPlayerId chainedWith     = std::nullopt;
    bool             isLord          = false;
    bool             revealedLoyal   = false;
    bool             revealedRebel   = false;
    bool             markedAntiMp    = false;
    int              killUsed        = 0;
    int              turnCount       = 0;
    int              damageDealt     = 0;
    bool             firstPeach      = true;
    bool             shijiahaoUsed   = false;
    bool             jiaxinUsed      = false;
    bool             qingjiaUsed     = false;
    bool             alarmUsed       = false;
};

struct SimState {
    MatchMode                    mode          = MatchMode::Classic;
    int                          round         = 1;
    int                          maxRounds     = 60;
    PlayerId                     viewerId      = kNoPlayer;
    Identity                     viewerIdentity = ID_ZP;
    TeamId                       viewerTeam    = TeamId::None;
    int                          playerCount   = 0;
    std::vector<CardId>          viewerHand;
    std::vector<SimPlayer>       players;
    std::array<std::array<int, kMaxPlayers + 1>, kMaxPlayers + 1> distanceMatrix{};
    std::array<int, kMaxPlayers + 1> attackRanges{};

    static SimState fromObservation(const PlayerObservation& obs);

    const SimPlayer* findPlayer(PlayerId pid) const;
    SimPlayer*       findPlayer(PlayerId pid);

    int distance(PlayerId a, PlayerId b) const;
    int attackRange(PlayerId pid) const;
    bool isTeamAlly(PlayerId a, PlayerId b) const;
    TerminalVerdict checkTerminal() const;

    // 确定性动作应用（与真实引擎共享规则语义，供差分测试严格验证）
    void applyDeterministic(const GameCommand& cmd, bool forceHit, bool forceNegated);
};

// 公开事件贝叶斯身份信念（用于经典模式，严禁读取真实未亮明身份）
struct IdentityBelief {
    double pLoyal = 0.45;
    double pRebel = 0.45;
    double pSpy   = 0.10;

    void normalize() {
        const double s = pLoyal + pRebel + pSpy;
        if (s > 1e-9) { pLoyal /= s; pRebel /= s; pSpy /= s; }
        else { pLoyal = 0.45; pRebel = 0.45; pSpy = 0.10; }
    }
};

// ==================== 四种可切换策略 ====================

// 1. 合法均匀随机策略（下界基准与模糊压测）
class RandomPolicy final : public IAIPolicy {
public:
    PolicyMetadata metadata() const override;
    PolicyDecision decidePlay(const PlayerObservation& obs,
                              const std::vector<GameCommand>& legalCmds,
                              std::mt19937_64& aiRng) override;
    PolicyDecision decideResponse(const PlayerObservation& obs,
                                  const ResponseContext& ctx,
                                  const std::vector<GameCommand>& legalResponses,
                                  std::mt19937_64& aiRng) override;
};

// 2. 快速启发式策略（显式 6 维团队/身份特征评分 + 超时回退基础）
class HeuristicPolicy final : public IAIPolicy {
public:
    PolicyMetadata metadata() const override;
    PolicyDecision decidePlay(const PlayerObservation& obs,
                              const std::vector<GameCommand>& legalCmds,
                              std::mt19937_64& aiRng) override;
    PolicyDecision decideResponse(const PlayerObservation& obs,
                                  const ResponseContext& ctx,
                                  const std::vector<GameCommand>& legalResponses,
                                  std::mt19937_64& aiRng) override;
    void onPublicEvent(const GameEvent& ev) override;
    void resetMatch(MatchMode mode, int playerCount) override;

    static double evaluateTeamState(const SimState& sim, TeamId perspectiveTeam);
    static double scoreCommandHeuristic(const PlayerObservation& obs,
                                        const UnknownPoolCounts& pool,
                                        const GameCommand& cmd,
                                        const std::array<IdentityBelief, kMaxPlayers + 1>& beliefs);

private:
    std::array<IdentityBelief, kMaxPlayers + 1> beliefs_{};
};

// 3. 5v5 团战专用：双阵营零和概率响应 Bounded Expecti-AlphaBeta 搜索策略
class TeamAlphaBetaPolicy final : public IAIPolicy {
public:
    explicit TeamAlphaBetaPolicy(SearchBudget budget = { 2, 96, 0, true });

    PolicyMetadata metadata() const override;
    PolicyDecision decidePlay(const PlayerObservation& obs,
                              const std::vector<GameCommand>& legalCmds,
                              std::mt19937_64& aiRng) override;
    PolicyDecision decideResponse(const PlayerObservation& obs,
                                  const ResponseContext& ctx,
                                  const std::vector<GameCommand>& legalResponses,
                                  std::mt19937_64& aiRng) override;

private:
    double expectedMoveValue(const PlayerObservation& obs,
                             const UnknownPoolCounts& pool,
                             const SimState& baseSim,
                             const GameCommand& cmd,
                             int depthLeft,
                             double alpha,
                             double beta,
                             int& nodesVisited,
                             bool& hitFuse,
                             int64_t deadlineUs) const;
    double enemyReplyMinValue(const PlayerObservation& obs,
                              const UnknownPoolCounts& pool,
                              const SimState& stateAfterOurMove,
                              double alpha,
                              double beta,
                              int& nodesVisited,
                              bool& hitFuse,
                              int64_t deadlineUs) const;

    SearchBudget budget_;
};

// 4. 经典身份专用：多方非零和公开信念期望展望（禁用两方零和 Alpha-Beta）
class ClassicBeliefPolicy final : public IAIPolicy {
public:
    explicit ClassicBeliefPolicy(SearchBudget budget = { 1, 64, 0, true });

    PolicyMetadata metadata() const override;
    PolicyDecision decidePlay(const PlayerObservation& obs,
                              const std::vector<GameCommand>& legalCmds,
                              std::mt19937_64& aiRng) override;
    PolicyDecision decideResponse(const PlayerObservation& obs,
                                  const ResponseContext& ctx,
                                  const std::vector<GameCommand>& legalResponses,
                                  std::mt19937_64& aiRng) override;
    void onPublicEvent(const GameEvent& ev) override;
    void resetMatch(MatchMode mode, int playerCount) override;

    double evaluateClassicUtility(const SimState& sim, const PlayerObservation& obs) const;

private:
    SearchBudget budget_;
    std::array<IdentityBelief, kMaxPlayers + 1> beliefs_{};
};

// 5. 自动按模式分派策略（5v5 -> TeamAlphaBetaPolicy，经典 -> ClassicBeliefPolicy）
class SmartPolicy final : public IAIPolicy {
public:
    explicit SmartPolicy(SearchBudget teamBudget = { 2, 96, 0, true },
                         SearchBudget classicBudget = { 1, 64, 0, true });

    PolicyMetadata metadata() const override;
    PolicyDecision decidePlay(const PlayerObservation& obs,
                              const std::vector<GameCommand>& legalCmds,
                              std::mt19937_64& aiRng) override;
    PolicyDecision decideResponse(const PlayerObservation& obs,
                                  const ResponseContext& ctx,
                                  const std::vector<GameCommand>& legalResponses,
                                  std::mt19937_64& aiRng) override;
    void onPublicEvent(const GameEvent& ev) override;
    void resetMatch(MatchMode mode, int playerCount) override;

private:
    TeamAlphaBetaPolicy teamPolicy_;
    ClassicBeliefPolicy classicPolicy_;
    MatchMode activeMode_ = MatchMode::Classic;
};

enum class AIPolicyKind : uint8_t {
    Smart         = 0, // 自动分派：5v5 -> TeamAlphaBeta，经典 -> ClassicBelief
    TeamAlphaBeta = 1,
    ClassicBelief = 2,
    Heuristic     = 3,
    Random        = 4
};

inline std::unique_ptr<IAIPolicy> createAIPolicy(AIPolicyKind kind,
                                                 SearchBudget budget = { 2, 96, 0, true }) {
    switch (kind) {
        case AIPolicyKind::Random:
            return std::make_unique<RandomPolicy>();
        case AIPolicyKind::Heuristic:
            return std::make_unique<HeuristicPolicy>();
        case AIPolicyKind::TeamAlphaBeta:
            return std::make_unique<TeamAlphaBetaPolicy>(budget);
        case AIPolicyKind::ClassicBelief: {
            SearchBudget cb = budget;
            cb.maxDepth = (cb.maxDepth > 1) ? 1 : cb.maxDepth;
            cb.maxNodes = (cb.maxNodes > 64) ? 64 : cb.maxNodes;
            return std::make_unique<ClassicBeliefPolicy>(cb);
        }
        case AIPolicyKind::Smart:
        default: {
            SearchBudget cb = budget;
            cb.maxDepth = 1;
            cb.maxNodes = 64;
            return std::make_unique<SmartPolicy>(budget, cb);
        }
    }
}

} // namespace pig
