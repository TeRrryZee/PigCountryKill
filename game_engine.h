#pragma once
#include <vector>
#include <deque>
#include <string>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include "cards.h"

class AIBrain;

// AI 决策结构（GameEngine 需要完整定义）
struct AIDecision {
    unsigned char card = 0;
    int target = 0;
    bool skip = false;
};

const int MAX_HP = 4;

enum Identity { ID_MP, ID_ZP, ID_FP, ID_NJ };

inline const char* identityName(Identity id) {
    switch (id) {
        case ID_MP: return "主猪";
        case ID_ZP: return "忠猪";
        case ID_FP: return "反猪";
        case ID_NJ: return "内奸";
    }
    return "";
}

// ==================== 玩家 ====================
struct Player {
    int  id = 0;
    Identity identity = ID_ZP;
    bool alive        = true;
    int  hp           = MAX_HP;
    int  maxHp        = MAX_HP;
    bool is_loyal     = false;
    bool is_rebel     = false;
    bool is_anti_mp   = false;
    std::deque<unsigned char> hand;

    // 装备区 0xFF=空
    unsigned char weapon   = 0xFF;
    unsigned char armor    = 0xFF;
    unsigned char mount_p1 = 0xFF;  // +1马
    unsigned char mount_m1 = 0xFF;  // -1马

    // 延时锦囊
    unsigned char delayed = 0xFF;    // 判定区 (乐不思蜀/闪电)
    int kill_used = 0;
};

// ==================== 动作信息 ====================
struct ActionInfo {
    enum Type { NONE, DRAW, HEAL, EQUIP, KILL, DODGE, DUEL, AREA_SPELL,
                WUXIE, DAMAGE, DIE, DISMANTLE, STEAL, GARDEN, DELAYED,
                TURN_START, TURN_END };
    Type type   = NONE;
    int  from   = 0;
    int  to     = 0;
    unsigned char card = 0;
    std::string msg;

    bool hasArrow() const {
        return type == KILL || type == DUEL || type == DAMAGE || type == DODGE
            || type == DISMANTLE || type == STEAL;
    }
};

// ==================== 游戏引擎 ====================
class GameEngine {
public:
    GameEngine();
    ~GameEngine();

    void initRandom();
    void initFixed(int playerCount);

    ActionInfo step();
    bool isGameOver() const { return m_gameOver; }
    const std::string& result() const { return m_gameResult; }

    int  playerCount()    const { return m_n; }
    int  currentPlayer()  const { return m_currentPlayer; }
    int  cardPileSize()   const { return (int)m_cardPile.size(); }
    int  discardPileSize() const { return (int)m_discardPile.size(); }
    unsigned char peekPile(int idx) const { return m_cardPile[idx]; }
    const Player& player(int i) const { return m_players[i-1]; }
    const std::vector<Player>& players() const { return m_players; }
    const std::vector<std::string>& recentLog() const { return m_log; }

    // AI 集成
    void setAIBrain(AIBrain* brain) { m_brain = brain; }
    int  findTargetFallback(int pid);       // 旧 AI 目标选择（公开给 AIBrain 桩）
    bool useWuxieFallback(int start, int target, bool help); // 旧 AI 无懈可击决策

private:
    void log(const std::string& s);
    void buildDeck();            // 构建104张牌堆并洗牌
    unsigned char drawOne();     // 从牌堆摸1张
    bool isAlive(int id) const;
    int  nextAlive(int now) const;
    void checkWin();
    void drawCard(int pid, int cnt);

    // 距离
    int  distance(int a, int b) const;

    // 目标选择
    int  findTarget(int pid);  // 旧 AI（向后兼容）

    // 伤害/死亡
    void takeDamage(int from, int to, int dmg = 1);
    void playerDie(int killer, int dead);

    // 锦囊
    bool useWuxie(int start, int target, bool help);
    void fight(int a, int b);
    void areaSpell(int caster, char type);
    void dismantle(int from, int to);
    void stealCard(int from, int to);
    void garden(int caster);
    void createCards(int pid);
    void borrowKnife(int caster);

    // 延时锦囊
    void placeDelayed(int target, unsigned char cardId);
    bool checkDelayed(int pid);

    // 出牌
    ActionInfo playOneCard(int pid);
    ActionInfo playKill(int pid, unsigned char cardId);
    ActionInfo playEquipment(int pid, unsigned char cardId);
    void replaceEquipment(int pid, unsigned char cardId);
    ActionInfo executeCardDecision(int pid, unsigned char card, int target);

    // AI
    AIBrain* m_brain = nullptr;
    std::deque<AIDecision> m_aiPlan;

    // 状态
    std::vector<Player> m_players;
    std::deque<unsigned char> m_cardPile;
    std::deque<unsigned char> m_discardPile;
    int  m_n = 0;
    int  m_currentPlayer = 1;
    bool m_gameOver      = false;
    std::string m_gameResult;

    enum Phase { PHASE_START, PHASE_DRAW, PHASE_PLAY, PHASE_END };
    Phase m_phase     = PHASE_START;
    int   m_drawCount = 0;
    int   m_handIdx   = 0;
    bool  m_turnFirstStep = true;

    std::vector<std::string> m_log;
};
