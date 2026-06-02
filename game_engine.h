#pragma once
#include <vector>
#include <deque>
#include <string>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include "cards.h"
#include "characters.h"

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
    PigCharacter character = CHAR_NONE;
    bool alive        = true;
    bool flipped      = false;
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

    // ---- 技能状态 ----
    int  damage_dealt  = 0;   // 本回合造成伤害次数
    int  damage_taken  = 0;   // 本回合受到伤害次数
    int  skill_draws   = 0;   // 脆皮猪受伤摸牌计数（每回合限2）
    bool first_peach   = true;// 舔芋猪-真香（本回合首次用桃）
    int  turn_count    = 0;   // 早八猪回合计数
    bool cannot_kill   = false;// 导员猪-请假条目标禁杀
    bool baofojiao_used= false;// 期末猪-抱佛脚是否发动
    bool shijiahao_used= false;// 嘉豪猪-是嘉豪每轮限一次
    bool jiaxin_used   = false;// 嘉欣猪-叫错了每回合限一次
    bool qingjia_used  = false;// 导员猪-请假条每回合限一次
    bool kousha_heal   = false;// 饿饿猪-干饭标记（此杀为桃转化，命中回血）
    bool kousha_undodge= false;// 羽球猪-扣杀标记（此杀不可闪）
    bool round_start_draw = false;// 导员猪-收到每轮摸1标记

    // ---- 新卡牌机制 ----
    bool wine_buff        = false;  // 酒: 下一张杀伤害+1
    unsigned char chained_with = 0xFF;  // 铁索连环: 连锁对象ID (0xFF=无)
    // ---- 统计数据（跨回合累积） ----
    int  accumKills   = 0;
    int  accumDamage  = 0;
    int  accumCards   = 0;
    int  accumRounds  = 0;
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
    enum Phase { PHASE_START, PHASE_DRAW, PHASE_PLAY, PHASE_END };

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
    void log(const std::string& s);    // 公开给AI使用
    int  findTargetFallback(int pid);       // 旧 AI 目标选择（公开给 AIBrain 桩）
    bool useWuxieFallback(int start, int target, bool help); // 旧 AI 无懈可击决策

    // 供 TeamBattleEngine 使用的公开接口
    void setCurrentPlayer(int id) { m_currentPlayer = id; }
    void setPhase(Phase p) { m_phase = p; m_drawCount = 0; m_handIdx = 0; }
    Player& playerRef(int i) { return m_players[i-1]; }
    void setPlayerCount(int n) { m_n = n; m_players.resize(n); }
    void forceGameOver(bool over, const std::string& result) { m_gameOver = over; m_gameResult = result; }
    std::deque<unsigned char>& cardPile() { return m_cardPile; }
    std::deque<unsigned char>& discardPile() { return m_discardPile; }
    void clearLog() { m_log.clear(); }
    void clearAiPlan() { m_aiPlan.clear(); }
    Phase currentPhase() const { return m_phase; }
    int countAllCards() const;  // 验证牌总数=162
    void loadCustomDeck();      // 从牌组.txt加载自定义牌组

private:
    void buildDeck();            // 构建104张牌堆并洗牌
    unsigned char drawOne();     // 从牌堆摸1张
    bool isAlive(int id) const;
    bool isTeamBattleMode() const;
    bool sameTeam(int a, int b) const;
    bool isHostileTarget(int actor, int target) const;
    int  resolveHostileTarget(int actor, int preferredTarget);
    int  nextAlive(int now) const;
    void checkWin();
    void drawCard(int pid, int cnt);

    // 距离
    int  distance(int a, int b);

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

    // 技能钩子
    void onRoundStart();
    void onTurnStart(int pid);
    bool onDrawPhase(int pid, int& drawCount);
    void onPlayPhase(int pid);
    bool onTargeting(int from, int to, unsigned char cardId);
    void onBeforeDamage(int from, int to, int& dmg);
    void onAfterDamage(int from, int to, int dmg);
    void onPlayerDying(int killer, int dead);
    void onTurnEnd(int pid);
    void onDistanceCheck(int a, int b, int& dist);
    void onHeal(int pid, int& amount);
    void resetTurnFlags(int pid);
    void resetRoundFlags();

    // 出牌
    ActionInfo playOneCard(int pid);
    ActionInfo playKill(int pid, unsigned char cardId);
    ActionInfo playKillTargeted(int pid, unsigned char cardId, int target);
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

    Phase m_phase     = PHASE_START;
    int   m_drawCount = 0;
    int   m_handIdx   = 0;
    bool  m_turnFirstStep = true;

    std::vector<std::string> m_log;
};
