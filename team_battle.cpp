#include "team_battle.h"
#include "ai_engine.h"
#include "commentary.h"
#include "debug_log.h"
#include <algorithm>
#include <cstdlib>

TeamBattleEngine::TeamBattleEngine() {
    m_brain = nullptr;  // 团战用旧AI(findTarget+playOneCard)，AIBrain不稳定
    m_redSlots.resize(5, 0);
    m_blueSlots.resize(5, 0);
    m_engine.setPlayerCount(10);
}

TeamBattleEngine::~TeamBattleEngine() { delete m_brain; }

void TeamBattleEngine::initBattle(const PigCharacter chars[10]) {
    DBG("initBattle: start");
    m_gameOver = false; m_winner = TEAM_RED; m_round = 1;
    m_engine.forceGameOver(false, "");   // 重置引擎 game over 标志
    m_engine.setPhase(GameEngine::PHASE_START);  // 重置回合阶段(含drawCount/handIdx)
    m_engine.clearAiPlan();              // 清空 AI 决策缓存
    // 1. 随机打乱 10 个角色
    PigCharacter shuffled[10];
    for (int i = 0; i < 10; i++) shuffled[i] = chars[i];
    for (int i = 0; i < 10; i++) {
        int j = rand() % 10;
        std::swap(shuffled[i], shuffled[j]);
    }

    // 2. 前 5 个给红队，后 5 个给蓝队
    for (int i = 0; i < 5; i++) {
        auto& tp = m_players[i];
        tp.data = Player{};  // 默认初始化
        tp.data.id = i + 1;
        tp.data.identity = ID_ZP;      // 红队=忠猪阵营
        tp.data.character = shuffled[i];
        tp.slot = i + 1;
        tp.team = TEAM_RED;
        tp.data.alive = true;
        int baseHp = charBaseHp(shuffled[i]);
        tp.data.hp = baseHp;
        tp.data.maxHp = baseHp;
        m_redSlots[i] = i + 1;
    }
    for (int i = 0; i < 5; i++) {
        int gi = i + 6;
        auto& tp = m_players[gi - 1];
        tp.data = Player{};
        tp.data.id = gi;
        tp.data.identity = ID_FP;      // 蓝队=反猪阵营
        tp.data.character = shuffled[i + 5];
        tp.slot = i + 1;
        tp.team = TEAM_BLUE;
        tp.data.alive = true;
        int baseHp = charBaseHp(shuffled[i + 5]);
        tp.data.hp = baseHp;
        tp.data.maxHp = baseHp;
        m_blueSlots[i] = gi;
    }

    // 3. 构建牌堆并同步到内部引擎
    DBG("syncToEngine");
    syncToEngine();
    // 重建牌堆（162张自定义牌组）
    m_engine.cardPile().clear();
    m_engine.discardPile().clear();
    for (int i = 0; i < DECK_SIZE; i++)
        m_engine.cardPile().push_back((unsigned char)i);
    // Fisher-Yates 洗牌
    int deckSz = (int)m_engine.cardPile().size();
    for (int i = 0; i < deckSz; i++) {
        int j = rand() % deckSz;
        std::swap(m_engine.cardPile()[i], m_engine.cardPile()[j]);
    }

    // 4. 每人摸 4 张初始手牌
    for (int i = 0; i < 10; i++) {
        Player& p = m_engine.playerRef(i + 1);
        for (int k = 0; k < 4; k++) {
            if (!m_engine.cardPile().empty()) {
                p.hand.push_back(m_engine.cardPile().front());
                m_engine.cardPile().pop_front();
            }
        }
    }

    // 5. 随机先后手
    m_redFirst = (rand() % 2 == 0);
    m_round = 1;
    m_gameOver = false;
    m_winner = TEAM_RED;
    m_log.clear();
    syncFromEngine();
    buildTurnOrder();

    m_log.push_back(m_redFirst ? "红队先手！" : "蓝队先手！");
    DBG("initBattle: done");
}

// ==================== 同步 ====================
void TeamBattleEngine::syncToEngine() {
    for (int i = 0; i < 10; i++) {
        Player& ep = m_engine.playerRef(i + 1);
        ep = m_players[i].data;
    }
}

void TeamBattleEngine::syncFromEngine() {
    for (int i = 0; i < 10; i++) {
        m_players[i].data = m_engine.player(i + 1);
        // slot 和 team 保持不变
    }
}

// ==================== 回合顺序 ====================
void TeamBattleEngine::buildTurnOrder() {
    m_turnOrder.clear();
    for (int s = 1; s <= 5; s++) {
        int redId = m_redSlots[s - 1];
        int blueId = m_blueSlots[s - 1];

        auto push = [&](int id) {
            if (id > 0 && m_players[id - 1].data.alive)
                m_turnOrder.push_back(id);
        };

        if (m_redFirst) { push(redId); push(blueId); }
        else            { push(blueId); push(redId); }
    }
    m_turnIdx = 0;
}

// ==================== 距离 ====================
int TeamBattleEngine::teamDistance(int aId, int bId) const {
    if (aId == bId) return 0;
    const TeamPlayer& a = m_players[aId - 1];
    const TeamPlayer& b = m_players[bId - 1];

    // 同阵营 → 距离 1
    if (a.team == b.team) return 1;

    // 跨阵营 → 环形站位差 + 1
    int diff = abs(a.slot - b.slot);
    int wrap = 5 - diff;
    return (diff < wrap ? diff : wrap) + 1;
}

int TeamBattleEngine::countAllCards() const {
    return m_engine.countAllCards();
}

bool TeamBattleEngine::validateCardOwnership(std::string* error) const {
    return m_engine.validateCardOwnership(error);
}

bool TeamBattleEngine::validateSlots(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };

    if (m_redSlots.size() != 5 || m_blueSlots.size() != 5)
        return fail("slot vectors must both have length 5");

    bool seen[11] = {false};
    auto validateTeamSlots = [&](const std::vector<int>& slots, Team team, int minId, int maxId) -> bool {
        for (int i = 0; i < 5; ++i) {
            int id = slots[i];
            if (id == 0) continue;
            if (id < minId || id > maxId)
                return fail("slot id is outside its team range");
            if (seen[id])
                return fail("slot id appears more than once");
            seen[id] = true;

            const TeamPlayer& tp = m_players[id - 1];
            if (tp.team != team)
                return fail("slot id belongs to the wrong team");
            if (tp.slot != i + 1)
                return fail("player slot field does not match slot vector position");
        }
        return true;
    };

    if (!validateTeamSlots(m_redSlots, TEAM_RED, 1, 5)) return false;
    if (!validateTeamSlots(m_blueSlots, TEAM_BLUE, 6, 10)) return false;

    for (int id = 1; id <= 10; ++id) {
        const TeamPlayer& tp = m_players[id - 1];
        if (tp.data.alive && !seen[id])
            return fail("alive player is missing from slots");
        if (!tp.data.alive && tp.slot != 0 && !seen[id])
            return fail("dead player has dangling slot field");
    }

    if (error) error->clear();
    return true;
}

// ==================== 死亡递补 ====================
void TeamBattleEngine::applyDeathReplace(int globalId) {
    const TeamPlayer& dead = m_players[globalId - 1];
    auto& slots = (dead.team == TEAM_RED) ? m_redSlots : m_blueSlots;

    for (int i = 0; i < 5; i++)
        if (slots[i] == globalId) slots[i] = 0;

    for (int i = 0; i < 4; i++) {
        if (slots[i] == 0 && slots[i + 1] != 0) {
            int moverId = slots[i + 1];
            slots[i] = moverId;
            slots[i + 1] = 0;
            m_players[moverId - 1].slot = i + 1;
        }
    }

    m_log.push_back(std::string("玩家") + std::to_string(globalId) + " 死亡，阵型递补");
}

// ==================== 胜负判定 ====================
void TeamBattleEngine::checkWin() {
    int redAlive = 0, blueAlive = 0, redHp = 0, blueHp = 0;
    for (int i = 0; i < 10; i++) {
        if (m_players[i].data.alive) {
            if (m_players[i].team == TEAM_RED) { redAlive++; redHp += m_players[i].data.hp; }
            else { blueAlive++; blueHp += m_players[i].data.hp; }
        }
    }

    if (redAlive == 0) { m_gameOver = true; m_winner = TEAM_BLUE; return; }
    if (blueAlive == 0) { m_gameOver = true; m_winner = TEAM_RED; return; }

    if (m_round > 20) {
        if (redAlive > blueAlive) { m_gameOver = true; m_winner = TEAM_RED; return; }
        if (blueAlive > redAlive) { m_gameOver = true; m_winner = TEAM_BLUE; return; }
        if (redHp > blueHp) { m_gameOver = true; m_winner = TEAM_RED; return; }
        if (blueHp > redHp) { m_gameOver = true; m_winner = TEAM_BLUE; return; }
        m_gameOver = true;
        m_winner = (rand() % 2) ? TEAM_RED : TEAM_BLUE;
        m_log.push_back("平局！随机判定胜负");
    }
}

// ==================== 主循环 ====================
ActionInfo TeamBattleEngine::step() {

    if (m_gameOver) {
        ActionInfo ai;
        ai.type = ActionInfo::DIE;
        ai.msg = (m_winner == TEAM_RED) ? "红队胜利！" : "蓝队胜利！";
        return ai;
    }

    // 检查回合队列
    if (m_turnIdx >= m_turnOrder.size()) {
        m_round++;
        buildTurnOrder();
        if (m_turnOrder.empty()) {
            checkWin();
            ActionInfo ai;
            ai.type = ActionInfo::DIE;
            ai.msg = "双方全灭";
            return ai;
        }
    }

    checkWin();
    if (m_gameOver) {
        ActionInfo ai;
        ai.type = ActionInfo::DIE;
        ai.msg = (m_winner == TEAM_RED) ? "红队胜利！" : "蓝队胜利！";
        return ai;
    }

    // 跳过死人（非递归循环，带保险）
    int skipGuard = 0;
    while (m_turnIdx < m_turnOrder.size() && skipGuard < 100) {
        m_currentGlobalId = m_turnOrder[m_turnIdx];
        if (m_players[m_currentGlobalId - 1].data.alive) break;
        m_turnIdx++;
        skipGuard++;
    }
    if (m_turnIdx >= m_turnOrder.size()) {
        // 全部是死人，重建回合顺序后从头再来
        m_round++;
        buildTurnOrder();
        if (m_turnOrder.empty()) {
            checkWin();
            ActionInfo ai2;
            ai2.type = ActionInfo::DIE;
            ai2.msg = (m_winner == TEAM_RED) ? "红队胜利！" : "蓝队胜利！";
            return ai2;
        }
        m_currentGlobalId = m_turnOrder[0];
    }

    // 同步并运行一步
    syncToEngine();
    m_engine.setCurrentPlayer(m_currentGlobalId);

    // 调用引擎的单步
    {
        char buf[64]; snprintf(buf, sizeof(buf), "engine.step() pid=%d round=%d phase=%d alive=%d",
            m_currentGlobalId, m_round, (int)m_engine.currentPhase(), (int)m_players[m_currentGlobalId-1].data.alive);
        DBG(buf);
    }
    ActionInfo ai = m_engine.step();
    DBG("engine.step() returned");

    syncFromEngine();

    // 生成战报（非平凡事件）
    if (ai.type != ActionInfo::NONE && ai.type != ActionInfo::TURN_START &&
        ai.type != ActionInfo::TURN_END && ai.type != ActionInfo::DRAW) {
        BattleCommentary bc;
        const char* actorN = charName(m_players[m_currentGlobalId - 1].data.character);
        const char* targetN = (ai.to > 0 && ai.to <= 10) ? charName(m_players[ai.to - 1].data.character) : nullptr;
        std::string line = bc.generate(actorN, targetN, ai.card, ai);
        if (!line.empty()) m_log.push_back(line);
    }

    // 如果引擎返回回合结束，切换下一个玩家
    if (ai.type == ActionInfo::TURN_END || m_engine.currentPhase() == GameEngine::PHASE_START) {
        m_turnIdx++;
        // 检查死亡并递补
        for (int i = 0; i < 10; i++) {
            if (!m_players[i].data.alive && m_players[i].slot > 0) {
                applyDeathReplace(i + 1);
                m_players[i].slot = 0;
            }
        }
        // 修复存活者 slot
        for (int i = 0; i < 5; i++) {
            if (m_redSlots[i] > 0) m_players[m_redSlots[i] - 1].slot = i + 1;
            if (m_blueSlots[i] > 0) m_players[m_blueSlots[i] - 1].slot = i + 1;
        }
        // 如果该玩家回合结束了但刚刚被杀，从 turnOrder 中移除
        if (!m_players[m_currentGlobalId - 1].data.alive) {
            buildTurnOrder();
        }
        // 修复 slot（递补后重新赋值）
        for (int i = 0; i < 5; i++) {
            if (m_redSlots[i] > 0) m_players[m_redSlots[i] - 1].slot = i + 1;
            if (m_blueSlots[i] > 0) m_players[m_blueSlots[i] - 1].slot = i + 1;
        }
    }

    // 追加引擎日志
    const auto& engineLog = m_engine.recentLog();
    for (const auto& s : engineLog)
        m_log.push_back(s);
    m_engine.clearLog();

    return ai;
}
