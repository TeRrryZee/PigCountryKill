// ====================================================================
//  ai_engine.cpp — AI 引擎实现 (BT + Minimax + Alpha-Beta)
// ====================================================================
#include "ai_engine.h"
#include "runtime_context.h"
#include "team_battle.h"
#include "cards.h"
#include <cmath>
#include <algorithm>

// ==================== BT 节点实现 ====================
BTStatus BTSelector::tick(BTBlackboard& bb) {
    for (auto& child : children) {
        if (child->tick(bb) == BTStatus::SUCCESS)
            return BTStatus::SUCCESS;
    }
    return BTStatus::FAILURE;
}

BTStatus BTSequence::tick(BTBlackboard& bb) {
    for (auto& child : children) {
        if (child->tick(bb) == BTStatus::FAILURE)
            return BTStatus::FAILURE;
    }
    return BTStatus::SUCCESS;
}

BTStatus BTCondition::tick(BTBlackboard& bb) {
    return predicate(bb) ? BTStatus::SUCCESS : BTStatus::FAILURE;
}

BTStatus BTAction::tick(BTBlackboard& bb) {
    actionFn(bb);
    return BTStatus::SUCCESS;
}

// ==================== AIBrain 构造 ====================
AIBrain::AIBrain() {
    buildBT();
}

// ==================== 目标选择（复刻旧逻辑） ====================
int AIBrain::findTarget(GameEngine& engine, int pid) {
    const Player& self = engine.player(pid);
    int n = engine.playerCount();

    // 团队模式：只选对手
    if (g_runtime && g_runtime->mode == MODE_TEAM_BATTLE && g_runtime->teamBattle) {
        Team myTeam = g_runtime->teamBattle->playerTeam(pid);
        int best = 0, bestHp = 999;
        for (int i = 1; i <= n; i++) {
            if (i == pid || !engine.player(i).alive) continue;
            if (g_runtime->teamBattle->playerTeam(i) == myTeam) continue;
            if (engine.player(i).hp < bestHp) { bestHp = engine.player(i).hp; best = i; }
        }
        return best;
    }

    // --- 反猪：主猪 > 忠猪 > 非反猪 ---
    if (self.identity == ID_FP) {
        // 首先打主猪
        const Player& mp = engine.player(1);
        if (mp.alive && self.id != 1) return 1;
        // 然后打忠猪
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.identity == ID_ZP) return p.id;
        }
        // 其他非反猪
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.identity != ID_FP) return p.id;
        }
        return 0;
    }

    // --- 忠猪：已跳反 > 反猪 > 类反 > 其他人 ---
    if (self.identity == ID_ZP) {
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.is_rebel) return p.id;
        }
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.identity == ID_FP) return p.id;
        }
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.is_anti_mp) return p.id;
        }
        // fallback: 不杀MP、不杀忠猪、不杀已跳忠
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.identity != ID_MP && p.identity != ID_ZP && !p.is_loyal)
                return p.id;
        }
        return 0;
    }

    // --- 主猪：已跳反 > 类反 > 反猪 > 其他人 ---
    if (self.identity == ID_MP) {
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.is_rebel) return p.id;
        }
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.is_anti_mp) return p.id;
        }
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.identity == ID_FP) return p.id;
        }
        // fallback: 不杀已跳忠和忠猪
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (!p.is_loyal && p.identity != ID_ZP)
                return p.id;
        }
        return 0;
    }

    // --- 内奸：平衡策略 ---
    if (self.identity == ID_NJ) {
        int rebelAlive = 0, loyalAlive = 0;
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive) continue;
            if (p.identity == ID_FP || p.is_rebel) rebelAlive++;
            else if (p.identity == ID_ZP || p.is_loyal || p.identity == ID_MP) loyalAlive++;
        }
        int otherAlive = rebelAlive + loyalAlive;

        // 只剩一个对手 → 直接打
        if (otherAlive <= 1) {
            for (int i = 1; i <= n; i++) {
                const Player& p = engine.player(i);
                if (!p.alive || p.id == pid) continue;
                return p.id;
            }
            return 0;
        }

        // 反贼多 → 装忠，打反贼
        if (rebelAlive > loyalAlive) {
            for (int i = 1; i <= n; i++) {
                const Player& p = engine.player(i);
                if (!p.alive || p.id == pid) continue;
                if (p.is_rebel) return p.id;
            }
            for (int i = 1; i <= n; i++) {
                const Player& p = engine.player(i);
                if (!p.alive || p.id == pid) continue;
                if (p.identity == ID_FP) return p.id;
            }
        }

        // 忠臣多 → 打忠臣/主猪
        if (loyalAlive > rebelAlive) {
            for (int i = 1; i <= n; i++) {
                const Player& p = engine.player(i);
                if (!p.alive || p.id == pid) continue;
                if (p.identity == ID_ZP) return p.id;
            }
            const Player& mp = engine.player(1);
            if (mp.alive && mp.id != pid) return 1;
        }

        // 均势 → 打血最少的
        int lowestHp = 999, bestTarget = 0;
        for (int i = 1; i <= n; i++) {
            const Player& p = engine.player(i);
            if (!p.alive || p.id == pid) continue;
            if (p.hp < lowestHp) {
                lowestHp = p.hp;
                bestTarget = p.id;
            }
        }
        return bestTarget;
    }

    return 0;
}

// ==================== 单牌决策 ====================
bool AIBrain::shouldPlayCard(GameEngine& engine, int pid,
                             unsigned char card, int& outTarget) {
    const Player& p = engine.player(pid);
    char type = cardType(card);

    switch (type) {
    case 'P': // 桃
        if (p.hp < p.maxHp) { outTarget = pid; return true; }
        return false;

    case 'E': { // 装备
        CardDef def = cardDef(card);
        if (def.range > 0 && p.weapon == 0xFF) { outTarget = pid; return true; }
        if (def.range == 0 && def.mountDist == 0 && p.armor == 0xFF) { outTarget = pid; return true; }
        if (def.mountDist > 0 && p.mount_p1 == 0xFF) { outTarget = pid; return true; }
        if (def.mountDist < 0 && p.mount_m1 == 0xFF) { outTarget = pid; return true; }
        return false;
    }

    case 'K': // 杀
        if (p.kill_used >= 1) {
            // 诸葛连弩允许无限出杀
            if (p.weapon == 0xFF || cardDef(p.weapon).range != 1) return false;
        }
        outTarget = findTarget(engine, pid);
        return outTarget > 0;

    case 'F': { // 决斗
        outTarget = findTarget(engine, pid);
        return outTarget > 0;
    }

    case 'N': // 南蛮入侵
    case 'W': // 万箭齐发
        outTarget = 0;
        return true;

    case 'J': // 无懈可击 — 不在自己回合主动用
        return false;

    case 'G': // 过河拆桥
    case 'S': { // 顺手牵羊
        outTarget = findTarget(engine, pid);
        return outTarget > 0;
    }

    case 'C': // 无中生有
    case 'Y': // 桃园结义
    case 'B': // 借刀杀人
    case 'H': // 五谷丰登
        outTarget = 0;
        return true;

    case 'T': // 闪电 — 对自己用
        outTarget = pid;
        return true;

    case 'L': // 乐不思蜀
    case 'U': { // 兵粮寸断
        outTarget = findTarget(engine, pid);
        return outTarget > 0;
    }
    case 'Z': // 酒 — 对自己增益
        outTarget = pid;
        return true;
    case 'R': { // 火攻
        outTarget = findTarget(engine, pid);
        return outTarget > 0;
    }
    case 'V': { // 铁索连环
        outTarget = findTarget(engine, pid);
        return outTarget > 0;
    }

    default:
        return false;
    }
}

// ==================== 主决策：planTurn（BT + Minimax） ====================
std::deque<AIDecision> AIBrain::planTurn(GameEngine& engine, int playerId) {
    std::deque<AIDecision> plan;
    const Player& p = engine.player(playerId);

    engine.log("[AI-思考] ========== 玩家" + std::to_string(playerId) + "(" + std::string(charName(engine.player(playerId).character)) + ") 开始决策 ==========");
    engine.log("[AI-思考] 手牌:" + std::to_string(engine.player(playerId).hand.size()) + "张 HP:" + std::to_string(engine.player(playerId).hp) + "/" + std::to_string(engine.player(playerId).maxHp));

    if (p.hand.empty() || !p.alive) {
        engine.log("[AI-决策] 跳过回合 (无手牌或已死亡)");
        plan.push_back({0, 0, true});
        return plan;
    }

    // 1. 运行行为树生成候选出牌
    BTBlackboard bb;
    bb.engine = &engine;
    bb.playerId = playerId;

    if (m_btRoot) m_btRoot->tick(bb);
    auto candidates = filterMoves(bb.candidates, playerId);

    for (auto& m : candidates) {
        engine.log("[AI-候选] " + std::string(cardName(m.card)) + " → 玩家" + std::to_string(m.to) + " 启发分:" + std::to_string((int)m.heuristicScore));
    }

    if (candidates.empty()) {
        engine.log("[AI-决策] 跳过回合 (无可用动作)");
        plan.push_back({0, 0, true});
        return plan;
    }

    // 2. 确定搜索深度
    int depth = 2;
    int aliveCount = 0;
    for (int i = 1; i <= engine.playerCount(); i++)
        if (engine.player(i).alive) aliveCount++;
    if (p.identity == ID_NJ) depth = 3;  // 内奸更深
    if (aliveCount <= 3) depth = 3;       // 残局更深

    // 3. 用 Minimax 评估每个候选
    GameSnapshot baseState = snapshotFromEngine(engine);
    float bestScore = -1e9f;
    AIMove bestMove = candidates[0];

    for (auto& move : candidates) {
        GameSnapshot nextState = applyMove(baseState, move);
        float score = minimax(nextState, depth, -1e9f, 1e9f, false, playerId);
        engine.log("[AI-评估] " + std::string(cardName(move.card)) + " → 玩家" + std::to_string(move.to) + " Minimax分:" + std::to_string((int)score));

        // 融合启发式分数（BT 的启发式作为先验）
        score += move.heuristicScore * 0.1f;

        if (score > bestScore) {
            bestScore = score;
            bestMove = move;
        }
    }

    engine.log("[AI-决策] 最终选择: " + std::string(cardName(bestMove.card)) + " → 玩家" + std::to_string(bestMove.to) + " 总分:" + std::to_string((int)bestScore));
    plan.push_back({bestMove.card, bestMove.to, false});
    return plan;
}

// ==================== 无懈可击决策 ====================
bool AIBrain::shouldWuxie(GameEngine& engine, int decider, int target, bool helping) {
    const Player& p = engine.player(decider);

    if (helping) {
        // 帮 target：同阵营就帮
        const Player& tgt = engine.player(target);
        if (p.identity == ID_MP && (tgt.identity == ID_MP || tgt.is_loyal)) return true;
        if (p.identity == ID_ZP && (tgt.identity == ID_MP || tgt.is_loyal || tgt.identity == ID_ZP)) return true;
        if (p.identity == ID_FP && (tgt.is_rebel || tgt.identity == ID_FP)) return true;
        if (p.identity == ID_NJ) return true;
    } else {
        // 反 target：敌对阵营就反
        const Player& tgt = engine.player(target);
        if (p.identity == ID_MP && (tgt.is_rebel || tgt.identity == ID_FP)) return true;
        if (p.identity == ID_ZP && (tgt.is_rebel || tgt.identity == ID_FP)) return true;
        if (p.identity == ID_FP && (tgt.identity == ID_MP)) return true;
        if (p.identity == ID_NJ) return true;
    }

    return false;
}

// ==================== 移动生成 ====================
std::vector<AIMove> AIBrain::generateAllMoves(GameEngine& engine, int playerId) {
    // 通过行为树生成候选
    BTBlackboard bb;
    bb.engine = &engine;
    bb.playerId = playerId;

    if (m_btRoot) m_btRoot->tick(bb);
    return bb.candidates;
}

std::vector<AIMove> AIBrain::filterMoves(const std::vector<AIMove>& moves, int /*playerId*/) {
    // 去重：同类型牌同目标保留最高分
    std::vector<AIMove> filtered;
    for (const auto& m : moves) {
        bool dup = false;
        for (auto& f : filtered) {
            if (f.cardType == m.cardType && f.to == m.to) {
                if (m.heuristicScore > f.heuristicScore) f = m;
                dup = true;
                break;
            }
        }
        if (!dup) filtered.push_back(m);
    }

    // 按分数排序，保留 top 10
    std::sort(filtered.begin(), filtered.end(),
        [](const AIMove& a, const AIMove& b) { return a.heuristicScore > b.heuristicScore; });
    if ((int)filtered.size() > 10) filtered.resize(10);

    return filtered;
}

// ==================== Minimax + Alpha-Beta ====================
float AIBrain::minimax(GameSnapshot& state, int depth, float alpha, float beta,
                        bool maximizing, int perspectivePid) {
    if (depth <= 0 || isTerminal(state))
        return evaluate(state, perspectivePid);

    if (maximizing) {
        float maxEval = -1e9f;
        // 生成当前玩家的候选行动 (简化：从 snapshot 中生成)
        int actorId = perspectivePid;
        const auto* actor = &state.players[actorId - 1];
        if (!actor->alive) return evaluate(state, perspectivePid);

        for (unsigned char c : actor->hand) {
            char ct = cardType(c);
            int to = 0;
            // 快速决定目标
            if (ct == 'P') {
                if (actor->hp < actor->maxHp) to = actorId;
                else continue;
            } else if (ct == 'K' || ct == 'F' || ct == 'G' || ct == 'S' || ct == 'L'
                       || ct == 'R' || ct == 'V' || ct == 'U') {
                // 找敌对目标（简化：第一个非友方存活玩家）
                for (const auto& mp : state.players) {
                    if (!mp.alive || mp.id == actorId) continue;
                    if (!isAlly(actor->identity, mp.identity)) { to = mp.id; break; }
                }
                if (to == 0) continue;
            } else if (ct == 'E' || ct == 'T' || ct == 'Z') {
                to = actorId;
            }
            // else: N,W,C,Y,H,B → to=0

            AIMove mv; mv.card = c; mv.from = actorId; mv.to = to; mv.cardType = ct;
            mv.heuristicScore = 0;
            GameSnapshot child = applyMove(state, mv);
            float eval = minimax(child, depth - 1, alpha, beta, false, perspectivePid);
            maxEval = std::max(maxEval, eval);
            alpha = std::max(alpha, eval);
            if (beta <= alpha) break;
        }
        return maxEval;
    } else {
        float minEval = 1e9f;
        // 对手回应：简化 — 只评估最差情况（下一个敌方玩家）
        int nextOpp = 0;
        for (const auto& mp : state.players) {
            if (!mp.alive || mp.id == perspectivePid) continue;
            if (!isAlly(state.players[perspectivePid - 1].identity, mp.identity)) {
                nextOpp = mp.id; break;
            }
        }
        if (nextOpp == 0) return evaluate(state, perspectivePid);

        const auto* opp = &state.players[nextOpp - 1];
        for (unsigned char c : opp->hand) {
            char ct = cardType(c);
            int to = 0;
            if (ct == 'P') {
                if (opp->hp < opp->maxHp) to = nextOpp;
                else continue;
            } else if (ct == 'K' || ct == 'F' || ct == 'G' || ct == 'S' || ct == 'L') {
                to = perspectivePid; // 对手打我方
            } else if (ct == 'E' || ct == 'T') {
                to = nextOpp;
            }

            AIMove mv; mv.card = c; mv.from = nextOpp; mv.to = to; mv.cardType = ct;
            mv.heuristicScore = 0;
            GameSnapshot child = applyMove(state, mv);
            float eval = minimax(child, depth - 1, alpha, beta, true, perspectivePid);
            minEval = std::min(minEval, eval);
            beta = std::min(beta, eval);
            if (beta <= alpha) break;
        }
        return minEval;
    }
}

// ==================== 评估函数 ====================
float AIBrain::evaluate(const GameSnapshot& state, int perspectivePid) {
    if (perspectivePid < 1 || perspectivePid > (int)state.players.size()) return 0;
    const auto& self = state.players[perspectivePid - 1];
    if (!self.alive) return -1000.0f;

    // 统计阵营
    bool mpAlive = false;
    int fpAlive = 0, zpAlive = 0, njAlive = 0;
    float alliedHP = 0, enemyHP = 0, alliedMaxHP = 0, enemyMaxHP = 0;
    int allies = 0, enemies = 0;

    for (const auto& p : state.players) {
        if (!p.alive) continue;
        switch (p.identity) {
            case ID_MP: mpAlive = true; break;
            case ID_FP: fpAlive++; break;
            case ID_ZP: zpAlive++; break;
            case ID_NJ: njAlive++; break;
        }
        if (p.id == perspectivePid) continue;
        if (p.identity == ID_NJ) continue;

        if (isAlly(self.identity, p.identity)) {
            alliedHP += p.hp;
            alliedMaxHP += p.maxHp;
            allies++;
        } else {
            enemyHP += p.hp;
            enemyMaxHP += p.maxHp;
            enemies++;
        }
    }

    // --- 终局检查 ---
    if (!mpAlive) {
        bool njWin = (njAlive == 1 && fpAlive == 0 && zpAlive == 0);
        if (self.identity == ID_FP) return 1000.0f;
        if (self.identity == ID_NJ && njWin) return 2000.0f;
        if (self.identity == ID_NJ && !njWin) return -1000.0f;
        if (self.identity == ID_MP || self.identity == ID_ZP) return -1000.0f;
    }
    if (fpAlive == 0 && njAlive == 0) {
        if (self.identity == ID_MP || self.identity == ID_ZP) return 1000.0f;
        return -1000.0f;
    }

    float score = 0.0f;

    // 组件1：阵营血量比率 (权重 50)
    float alliedRatio = alliedMaxHP > 0 ? alliedHP / alliedMaxHP : 0;
    float enemyRatio  = enemyMaxHP > 0  ? enemyHP / enemyMaxHP  : 0;
    score += (alliedRatio - enemyRatio) * 50.0f;

    // 组件2：人数优势 (权重 15)
    score += (allies - enemies) * W_PLAYER_COUNT;

    // 组件3：自身血量 (权重 30)
    score += (float)self.hp / self.maxHp * 30.0f;

    // 组件4：装备评估
    if (self.weapon != 0xFF) score += W_EQUIP + cardDef(self.weapon).range * 1.5f;
    if (self.armor != 0xFF)  score += W_EQUIP + 1.0f;
    if (self.mount_p1 != 0xFF) score += 2.0f;
    if (self.mount_m1 != 0xFF) score += 2.5f;

    // 组件5：手牌质量
    for (auto c : self.hand) {
        switch (cardType(c)) {
            case 'P': score += W_HAND_PEACH; break;
            case 'K': score += W_HAND_KILL; break;
            case 'D': score += W_HAND_DODGE; break;
            case 'J': score += W_HAND_WUXIE; break;
            case 'G': case 'S': score += W_HAND_DISRUPT; break;
            case 'N': case 'W': score += W_HAND_AOE; break;
            case 'C': score += W_HAND_DRAW; break;
            default: score += 2.0f;
        }
    }
    score += self.unknownCards * 2.0f;

    // 组件6：内奸特殊评估
    if (self.identity == ID_NJ) {
        float maxOtherHP = std::max(alliedHP, enemyHP);
        float njAdvantage = (self.hp * 2.0f) - maxOtherHP;
        score += njAdvantage * 10.0f;
        if (!mpAlive && (allies + enemies) > 0) score -= 500.0f;
        if (allies + enemies <= 1) score += 100.0f;
    }

    // 组件7：位置/距离（简化）
    int minDistToEnemy = 999;
    for (const auto& p : state.players) {
        if (!p.alive || p.id == self.id) continue;
        if (!isAlly(self.identity, p.identity)) {
            int dist = abs(self.id - p.id);
            dist = std::min(dist, state.playerCount - dist);
            minDistToEnemy = std::min(minDistToEnemy, dist);
        }
    }
    if (minDistToEnemy == 1 && self.mount_p1 == 0xFF) score -= W_POSITION;
    if (minDistToEnemy >= 3) score += 2.0f;

    return score;
}

GameSnapshot AIBrain::snapshotFromEngine(GameEngine& engine) {
    GameSnapshot snap;
    snap.playerCount = engine.playerCount();
    snap.currentPlayer = engine.currentPlayer();
    snap.gameOver = engine.isGameOver();
    snap.gameResult = engine.result();
    snap.cardPile.clear();
    snap.discardPile.clear();

    for (int i = 1; i <= snap.playerCount; i++) {
        const Player& p = engine.player(i);
        MiniPlayer mp;
        mp.id = p.id; mp.hp = p.hp; mp.maxHp = p.maxHp;
        mp.identity = p.identity; mp.alive = p.alive;
        mp.is_loyal = p.is_loyal; mp.is_rebel = p.is_rebel; mp.is_anti_mp = p.is_anti_mp;
        mp.weapon = p.weapon; mp.armor = p.armor;
        mp.mount_p1 = p.mount_p1; mp.mount_m1 = p.mount_m1;
        mp.delayed = p.delayed; mp.kill_used = p.kill_used;
        mp.character = p.character; mp.flipped = p.flipped;
        mp.hand = p.hand;
        mp.unknownCards = 0;
        snap.players.push_back(mp);
    }

    return snap;
}

GameSnapshot AIBrain::applyMove(const GameSnapshot& state, const AIMove& move) {
    GameSnapshot ns = state; // 深拷贝

    auto* actor = &ns.players[move.from - 1];
    auto* target = move.to > 0 ? &ns.players[move.to - 1] : nullptr;

    // 从手牌移除
    auto it = std::find(actor->hand.begin(), actor->hand.end(), move.card);
    if (it != actor->hand.end()) actor->hand.erase(it);

    switch (move.cardType) {
    case 'P': // 桃
        if (target && target->alive && target->hp < target->maxHp)
            target->hp++;
        break;

    case 'K': // 杀
        if (target && target->alive) {
            // 简化：50% 命中
            bool dodged = false;
            for (auto c : target->hand) if (cardType(c) == 'D') dodged = true;
            if (dodged) {
                auto dit = std::find_if(target->hand.begin(), target->hand.end(),
                    [](unsigned char c) { return cardType(c) == 'D'; });
                if (dit != target->hand.end()) target->hand.erase(dit);
            } else {
                target->hp--;
                if (target->hp <= 0) target->alive = false;
            }
            actor->kill_used++;
        }
        break;

    case 'F': // 决斗
        if (target && target->alive) {
            int aKills = 0, tKills = 0;
            for (auto c : actor->hand) if (cardType(c) == 'K') aKills++;
            for (auto c : target->hand) if (cardType(c) == 'K') tKills++;
            if (aKills >= tKills) {
                target->hp--;
                if (target->hp <= 0) target->alive = false;
            } else {
                actor->hp--;
                if (actor->hp <= 0) actor->alive = false;
            }
        }
        break;

    case 'N': // 南蛮入侵
    case 'W': // 万箭齐发
        for (auto& p : ns.players) {
            if (!p.alive || p.id == actor->id) continue;
            bool dodged = false;
            for (auto c : p.hand) {
                if (move.cardType == 'N' && cardType(c) == 'K') { dodged = true; break; }
                if (move.cardType == 'W' && cardType(c) == 'D') { dodged = true; break; }
            }
            if (!dodged) {
                p.hp--;
                if (p.hp <= 0) p.alive = false;
            }
        }
        break;

    case 'G': // 过河拆桥
        if (target && target->alive) {
            // 优先拆装备
            if (target->weapon != 0xFF) target->weapon = 0xFF;
            else if (target->armor != 0xFF) target->armor = 0xFF;
            else if (target->mount_p1 != 0xFF) target->mount_p1 = 0xFF;
            else if (target->mount_m1 != 0xFF) target->mount_m1 = 0xFF;
            else if (!target->hand.empty())
                target->hand.pop_front();
        }
        break;

    case 'S': // 顺手牵羊
        if (target && target->alive && !target->hand.empty()) {
            unsigned char stolen = target->hand.front();
            target->hand.pop_front();
            actor->hand.push_back(stolen);
        }
        break;

    case 'C': // 无中生有
        actor->unknownCards += 2;
        break;

    case 'Y': // 桃园结义
        for (auto& p : ns.players)
            if (p.alive && p.hp < p.maxHp) p.hp++;
        break;

    case 'H': // 五谷丰登
        for (auto& p : ns.players)
            if (p.alive) p.unknownCards++;
        break;

    case 'B': // 借刀杀人
        if (target && target->alive && target->weapon != 0xFF) {
            target->hp--;
            if (target->hp <= 0) target->alive = false;
        }
        break;

    case 'L': // 乐不思蜀
        if (target) target->delayed = move.card;
        break;

    case 'T': // 闪电
        actor->delayed = move.card;
        break;

    case 'Z': // 酒
        // 下张杀伤害+1 (简化：直接评估为小正面)
        break;

    case 'R': // 火攻
        if (target && target->alive && !target->hand.empty()) {
            // 简化：弃1张手牌
            target->hand.pop_front();
        }
        break;

    case 'V': // 铁索连环
        // 简化：不影响状态评估
        break;

    case 'U': // 兵粮寸断
        if (target) target->delayed = move.card;
        break;

    case 'E': // 装备
        if (target) {
            CardDef def = cardDef(move.card);
            if (def.range > 0) target->weapon = move.card;
            else if (def.range == 0 && def.mountDist == 0) target->armor = move.card;
            else if (def.mountDist > 0) target->mount_p1 = move.card;
            else if (def.mountDist < 0) target->mount_m1 = move.card;
        }
        break;
    }

    // 检查终端条件
    bool mpAlive = false; int fpCnt = 0, njCnt = 0;
    for (auto& p : ns.players) {
        if (!p.alive) continue;
        if (p.identity == ID_MP) mpAlive = true;
        if (p.identity == ID_FP) fpCnt++;
        if (p.identity == ID_NJ) njCnt++;
    }
    if (!mpAlive) { ns.gameOver = true; ns.gameResult = "反猪"; }
    else if (fpCnt == 0 && njCnt == 0) { ns.gameOver = true; ns.gameResult = "主猪"; }

    return ns;
}

bool AIBrain::isTerminal(const GameSnapshot& state) {
    return state.gameOver;
}

bool AIBrain::isAlly(Identity self, Identity other) {
    if (self == ID_MP || self == ID_ZP)
        return other == ID_MP || other == ID_ZP;
    if (self == ID_FP)
        return other == ID_FP;
    return false; // NJ has no allies
}

// ==================== 行为树构建 ====================
void AIBrain::buildBT() {
    auto root = std::make_unique<BTSelector>();

    // --- 辅助：计算与敌方/友方人数 ---
    auto countFactions = [](BTBlackboard& bb, int& allies, int& enemies) {
        allies = 0; enemies = 0;
        const Player& self = bb.engine->player(bb.playerId);
        int n = bb.engine->playerCount();
        for (int i = 1; i <= n; i++) {
            const Player& p = bb.engine->player(i);
            if (!p.alive) continue;
            if (p.id == bb.playerId) { allies++; continue; }
            if (p.identity == ID_NJ) continue;
            if (AIBrain::isAlly(self.identity, p.identity)) allies++;
            else enemies++;
        }
    };

    // 1) 濒死自救：HP < maxHp 且有桃
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                if (p.hp >= p.maxHp) return false;
                for (auto c : p.hand)
                    if (cardType(c) == 'P') return true;
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand) {
                    if (cardType(c) == 'P') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = bb.playerId; mv.cardType = 'P';
                        mv.heuristicScore = 100.0f;
                        bb.candidates.push_back(mv);
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 濒死自救 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 2) 救濒死队友
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& self = bb.engine->player(bb.playerId);
                bool hasPeach = false;
                for (auto c : self.hand) if (cardType(c) == 'P') { hasPeach = true; break; }
                if (!hasPeach) return false;
                // 检查是否有濒死队友
                int n = bb.engine->playerCount();
                for (int i = 1; i <= n; i++) {
                    const Player& p = bb.engine->player(i);
                    if (!p.alive || p.id == bb.playerId) continue;
                    if (p.hp <= 0 && AIBrain::isAlly(self.identity, p.identity))
                        return true;
                }
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [](BTBlackboard& bb) {
                const Player& self = bb.engine->player(bb.playerId);
                int n = bb.engine->playerCount();
                for (auto c : self.hand) {
                    if (cardType(c) != 'P') continue;
                    for (int i = 1; i <= n; i++) {
                        const Player& p = bb.engine->player(i);
                        if (!p.alive || p.id == bb.playerId) continue;
                        if (p.hp <= 0 && AIBrain::isAlly(self.identity, p.identity)) {
                            AIMove mv; mv.card = c; mv.from = bb.playerId;
                            mv.to = p.id; mv.cardType = 'P';
                            mv.heuristicScore = 90.0f;
                            bb.candidates.push_back(mv);
                        }
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 救队友 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 3) 上装备（空槽位优先）
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand) {
                    if (cardType(c) != 'E') continue;
                    CardDef def = cardDef(c);
                    if (def.range > 0 && p.weapon == 0xFF) return true;
                    if (def.range == 0 && def.mountDist == 0 && p.armor == 0xFF) return true;
                    if (def.mountDist > 0 && p.mount_p1 == 0xFF) return true;
                    if (def.mountDist < 0 && p.mount_m1 == 0xFF) return true;
                }
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand) {
                    if (cardType(c) != 'E') continue;
                    CardDef def = cardDef(c);
                    bool slotFree = false;
                    float score = 60.0f;
                    if (def.range > 0 && p.weapon == 0xFF) {
                        slotFree = true;
                        score += def.range * 2.0f; // 武器范围越大越好
                        if (def.range == 1) score += 5.0f; // 诸葛连弩加值
                    } else if (def.range == 0 && def.mountDist == 0 && p.armor == 0xFF) {
                        slotFree = true;
                        score += 10.0f; // 八卦阵很有价值
                    } else if (def.mountDist > 0 && p.mount_p1 == 0xFF) {
                        slotFree = true;
                        score += 4.0f;
                    } else if (def.mountDist < 0 && p.mount_m1 == 0xFF) {
                        slotFree = true;
                        score += 6.0f;
                    }
                    if (!slotFree) continue;
                    AIMove mv; mv.card = c; mv.from = bb.playerId;
                    mv.to = bb.playerId; mv.cardType = 'E';
                    mv.heuristicScore = score;
                    bb.candidates.push_back(mv);
                }
                bb.engine->log("[AI-BT] 触发分支: 装备 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 4) 贴延时锦囊（乐不思蜀/闪电）
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand)
                    if (cardType(c) == 'L' || cardType(c) == 'T') return true;
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [this](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand) {
                    char t = cardType(c);
                    if (t == 'T') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = bb.playerId; mv.cardType = 'T';
                        mv.heuristicScore = 50.0f;
                        bb.candidates.push_back(mv);
                    } else if (t == 'L') {
                        int tgt = findTarget(*bb.engine, bb.playerId);
                        if (tgt > 0) {
                            AIMove mv; mv.card = c; mv.from = bb.playerId;
                            mv.to = tgt; mv.cardType = 'L';
                            mv.heuristicScore = 45.0f;
                            bb.candidates.push_back(mv);
                        }
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 延时锦囊 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 5) AOE（南蛮/万箭）— 敌方多于友方时释放
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [countFactions](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                bool hasAOE = false;
                for (auto c : p.hand)
                    if (cardType(c) == 'N' || cardType(c) == 'W') { hasAOE = true; break; }
                if (!hasAOE) return false;
                int allies = 0, enemies = 0;
                countFactions(bb, allies, enemies);
                return enemies >= allies; // 敌方不少于友方就放 AOE
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand) {
                    char t = cardType(c);
                    if (t == 'N' || t == 'W') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = 0; mv.cardType = t;
                        mv.heuristicScore = 70.0f;
                        bb.candidates.push_back(mv);
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: AOE 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 6) 增益锦囊（无中生有/桃园结义/五谷丰登）
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand)
                    if (cardType(c) == 'C' || cardType(c) == 'Y' || cardType(c) == 'H')
                        return true;
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand) {
                    char t = cardType(c);
                    if (t == 'C') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = 0; mv.cardType = 'C'; mv.heuristicScore = 58.0f;
                        bb.candidates.push_back(mv);
                    } else if (t == 'Y') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = 0; mv.cardType = 'Y'; mv.heuristicScore = 55.0f;
                        bb.candidates.push_back(mv);
                    } else if (t == 'H') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = 0; mv.cardType = 'H'; mv.heuristicScore = 52.0f;
                        bb.candidates.push_back(mv);
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 增益锦囊 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 7) 过河拆桥/顺手牵羊 — 对最高价值目标
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand)
                    if (cardType(c) == 'G' || cardType(c) == 'S') return true;
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [this](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                int tgt = findTarget(*bb.engine, bb.playerId);
                if (tgt <= 0) return;
                for (auto c : p.hand) {
                    char t = cardType(c);
                    if (t == 'G' || t == 'S') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = tgt; mv.cardType = t;
                        mv.heuristicScore = (t == 'S') ? 68.0f : 65.0f; // 顺手更有价值
                        bb.candidates.push_back(mv);
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 拆顺 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 8) 决斗 — 对目标使用
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand)
                    if (cardType(c) == 'F') return true;
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [this](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                int tgt = findTarget(*bb.engine, bb.playerId);
                if (tgt <= 0) return;
                for (auto c : p.hand) {
                    if (cardType(c) == 'F') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = tgt; mv.cardType = 'F';
                        mv.heuristicScore = 40.0f;
                        bb.candidates.push_back(mv);
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 决斗 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 9) 出杀 — 对优先目标
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                if (p.kill_used >= 1) {
                    // 诸葛连弩允许无限出杀
                    if (p.weapon == 0xFF || cardDef(p.weapon).range != 1) return false;
                }
                for (auto c : p.hand)
                    if (cardType(c) == 'K') return true;
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [this](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                int tgt = findTarget(*bb.engine, bb.playerId);
                if (tgt <= 0) return;
                for (auto c : p.hand) {
                    if (cardType(c) == 'K') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = tgt; mv.cardType = 'K';
                        mv.heuristicScore = 60.0f;
                        bb.candidates.push_back(mv);
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 出杀 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    // 10) 借刀杀人 — 总是用
    {
        auto seq = std::make_unique<BTSequence>();
        seq->children.push_back(std::make_unique<BTCondition>(
            [](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                for (auto c : p.hand)
                    if (cardType(c) == 'B') return true;
                return false;
            }));
        seq->children.push_back(std::make_unique<BTAction>(
            [this](BTBlackboard& bb) {
                const Player& p = bb.engine->player(bb.playerId);
                int tgt = findTarget(*bb.engine, bb.playerId);
                for (auto c : p.hand) {
                    if (cardType(c) == 'B') {
                        AIMove mv; mv.card = c; mv.from = bb.playerId;
                        mv.to = (tgt > 0) ? tgt : 0; mv.cardType = 'B';
                        mv.heuristicScore = 38.0f;
                        bb.candidates.push_back(mv);
                    }
                }
                bb.engine->log("[AI-BT] 触发分支: 借刀杀人 候选动作:" + std::to_string(bb.candidates.size()) + "个");
            }));
        root->children.push_back(std::move(seq));
    }

    m_btRoot = std::move(root);
}
