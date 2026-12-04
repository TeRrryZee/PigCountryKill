#pragma once
#include <vector>
#include <deque>
#include <string>
#include "game_engine.h"

enum Team { TEAM_RED, TEAM_BLUE };

struct TeamPlayer {
    Player data;
    int slot;       // 1-5 站位号
    Team team;
};

class TeamBattleEngine {
public:
    TeamBattleEngine();
    ~TeamBattleEngine();

    // 初始化：传入 10 个角色，随机分两队各 5 人
    void initBattle(const PigCharacter chars[10]);

    // 步进——复用 ActionInfo，跟 GameEngine::step() 一样
    ActionInfo step();
    bool isGameOver() const { return m_gameOver; }
    int  currentPlayer() const { return m_currentGlobalId; }
    int  roundNumber()   const { return m_round; }
    Team winner()        const { return m_winner; }
    int  playerCount()   const { return 10; }

    // 查询
    const Player& player(int globalId) const;
    Team playerTeam(int globalId) const;
    const std::vector<int>& redSlots()  const { return m_redSlots; }
    const std::vector<int>& blueSlots() const { return m_blueSlots; }

    const std::vector<std::string>& recentLog() const;
    void logStr(const char* s) { m_log.push_back(s); }
    int  teamDistance(int a, int b) const;
    int  countAllCards() const;
    bool validateCardOwnership(std::string* error = nullptr) const;
    bool validateSlots(std::string* error = nullptr) const;

private:
    // 10 个角色数据（全局 ID 1-10, 红1-5 蓝6-10）
    TeamPlayer m_players[10];

    // 红蓝队站位（值为全局ID，空位=0）
    std::vector<int> m_redSlots;   // 5 个位置，初始化为 5 个 0
    std::vector<int> m_blueSlots;  // 5 个位置，初始化为 5 个 0

    GameEngine m_engine;     // 内部引擎（复用卡牌结算）
    AIBrain*   m_brain;      // AI 决策

    int  m_round = 0;
    int  m_currentGlobalId = 1;
    bool m_gameOver = false;
    Team m_winner = TEAM_RED;

    // 回合顺序队列
    std::vector<int> m_turnOrder;
    size_t m_turnIdx = 0;
    bool   m_redFirst;

    // 日志
    std::vector<std::string> m_log;

    // 内部方法
    void buildTurnOrder();
    void applyDeathReplace(int globalId);
    void syncToEngine();
    void syncFromEngine();
    void checkWin();
};

inline const Player& TeamBattleEngine::player(int globalId) const {
    return m_players[globalId - 1].data;
}

inline Team TeamBattleEngine::playerTeam(int globalId) const {
    return m_players[globalId - 1].team;
}

inline const std::vector<std::string>& TeamBattleEngine::recentLog() const {
    return m_log;
}
