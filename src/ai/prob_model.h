#pragma once
#include <functional>
#include "core/types.h"

namespace pig {

struct UnknownPoolCounts {
    int totalUnknown = 0; // N_U = drawPileCount + sum(other handCounts)
    int dodges       = 0; // M_D
    int kills        = 0; // M_K
    int peaches      = 0; // M_P
    int wuxies       = 0; // M_J
    int redCards     = 0; // M_Red (for 八卦阵)
    int spades       = 0; // M_Spade (for 舔芋猪 ♠->桃)
    int diamonds     = 0; // M_Diamond (for 羽球猪 ♦->杀)
};

// 严格仅从 PlayerObservation 可观测牌集扣除构造未知牌池计数（绝不接触隐藏手牌与抽牌堆序）
UnknownPoolCounts buildUnknownPool(const PlayerObservation& obs);

// 超几何分布：从 N 张未知牌（含 M 张目标牌）中无放回抽 h 张，至少抽到 1 张的精确概率
double hypergeomAtLeastOne(int drawCount, int successCount, int populationSize);

// 目标在面对某张【杀】时的综合规避概率（防具阻挡 + 未知手牌出闪）
double estimateKillEvadeProb(const PlayerObservation& obs,
                             const UnknownPoolCounts& pool,
                             PlayerId attacker,
                             PlayerId target,
                             CardId killCard,
                             bool undodgeable);

// 决斗中防守方手牌【杀】数严格多于进攻方剩余【杀】数的近似超几何尾概率
double estimateDuelLoseProb(const PlayerObservation& obs,
                            const UnknownPoolCounts& pool,
                            PlayerId target,
                            int attackerRemainingKills);

// 濒死角色自持至少 1 张【桃】（含舔芋猪♠转化）的概率
double estimateSelfPeachProb(const PlayerObservation& obs,
                             const UnknownPoolCounts& pool,
                             PlayerId target);

// 敌方存活角色群合计未知手牌中存在至少 1 张【无懈可击】的概率
double estimateEnemyWuxieProb(const PlayerObservation& obs,
                              const UnknownPoolCounts& pool,
                              const std::function<bool(const PlayerPublicView&)>& isEnemy);

} // namespace pig
