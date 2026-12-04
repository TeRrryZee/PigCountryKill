#pragma once
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "core/types.h"

namespace pig {

struct SearchBudget {
    int  maxDepth          = 2;
    int  maxNodes          = 96;   // 主要确定性预算
    int  maxMs             = 0;    // 0 = 关闭时间熔断(跨机器确定性)；>0 仅作实机紧急安全熔断
    bool deterministicMode = true;
};

struct PolicyMetadata {
    std::string  name    = "Heuristic";
    uint32_t     version = 1;
    SearchBudget budget{};
};

struct PolicyDecision {
    GameCommand command{};
    bool        hitTimeFuse = false;
    int         nodesVisited = 0;
};

class IAIPolicy {
public:
    virtual ~IAIPolicy() = default;

    virtual PolicyMetadata metadata() const = 0;

    // 出牌阶段决策：legalCmds 必然非空且包含 EndPlayPhase
    virtual PolicyDecision decidePlay(const PlayerObservation& obs,
                                      const std::vector<GameCommand>& legalCmds,
                                      std::mt19937_64& aiRng) = 0;

    // 响应阶段决策：legalResponses 必然非空且包含 Decline
    virtual PolicyDecision decideResponse(const PlayerObservation& obs,
                                          const ResponseContext& ctx,
                                          const std::vector<GameCommand>& legalResponses,
                                          std::mt19937_64& aiRng) = 0;

    // 脆皮猪死亡爆金币时杀手选择：true=弃手牌掉1血，false=弃装备翻面
    virtual bool chooseCuipiPenaltyDropHand(const PlayerObservation& obs,
                                            std::mt19937_64& aiRng) {
        (void)aiRng;
        for (const auto& p : obs.players) {
            if (p.id == obs.viewerId) {
                const bool hasEquip = (p.weapon != kNoCard || p.armor != kNoCard ||
                                       p.mountP1 != kNoCard || p.mountM1 != kNoCard);
                if (p.hp <= 1) return false;
                if (hasEquip && p.handCount >= 3) return false;
                return true;
            }
        }
        return true;
    }

    // 公开事件观察钩子（供经典模式信念模型更新公开行为推断，严禁窥视隐藏信息）
    virtual void onPublicEvent(const GameEvent& /*ev*/) {}
    virtual void resetMatch(MatchMode /*mode*/, int /*playerCount*/) {}
};

} // namespace pig
