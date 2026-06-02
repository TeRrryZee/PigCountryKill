// ====================================================================
//  ai_engine.h — AI 引擎接口：行为树 + Minimax + Alpha-Beta
// ====================================================================
#pragma once

#include <vector>
#include <deque>
#include <memory>
#include <functional>
#include "game_engine.h"

// ==================== Minimax 支持结构 ====================
struct MiniPlayer {
    int id, hp, maxHp;
    Identity identity;
    PigCharacter character;
    bool alive, flipped, is_loyal, is_rebel, is_anti_mp;
    unsigned char weapon, armor, mount_p1, mount_m1, delayed;
    int kill_used;
    std::deque<unsigned char> hand;
    int unknownCards;
};

struct GameSnapshot {
    std::vector<MiniPlayer> players;
    std::deque<unsigned char> cardPile;
    std::deque<unsigned char> discardPile;
    int currentPlayer, playerCount;
    bool gameOver;
    std::string gameResult;
};

struct AIMove {
    unsigned char card;
    int from, to;
    char cardType;
    float heuristicScore;
};

// ==================== 行为树节点 ====================
enum class BTStatus { SUCCESS, FAILURE, RUNNING };

struct BTBlackboard {
    GameEngine* engine = nullptr;
    int playerId = 0;
    std::vector<AIMove> candidates;
    AIMove bestMove;
};

struct BTNode {
    virtual ~BTNode() = default;
    virtual BTStatus tick(BTBlackboard& bb) = 0;
};

struct BTSelector : BTNode {
    std::vector<std::unique_ptr<BTNode>> children;
    BTStatus tick(BTBlackboard& bb) override;
};

struct BTSequence : BTNode {
    std::vector<std::unique_ptr<BTNode>> children;
    BTStatus tick(BTBlackboard& bb) override;
};

struct BTCondition : BTNode {
    std::function<bool(BTBlackboard&)> predicate;
    BTCondition() = default;
    explicit BTCondition(std::function<bool(BTBlackboard&)> pred) : predicate(std::move(pred)) {}
    BTStatus tick(BTBlackboard& bb) override;
};

struct BTAction : BTNode {
    std::function<void(BTBlackboard&)> actionFn;
    BTAction() = default;
    explicit BTAction(std::function<void(BTBlackboard&)> act) : actionFn(std::move(act)) {}
    BTStatus tick(BTBlackboard& bb) override;
};

// ==================== AI 大脑 ====================
class AIBrain {
public:
    AIBrain();

    // 主决策接口：为一个玩家规划出牌（每次返回 1 个决策）
    std::deque<AIDecision> planTurn(GameEngine& engine, int playerId);

    // 中断决策：是否出无懈可击
    bool shouldWuxie(GameEngine& engine, int decider, int target, bool helping);

private:
    // --- AI 核心逻辑 ---
    int  findTarget(GameEngine& engine, int pid);           // 目标选择
    bool shouldPlayCard(GameEngine& engine, int pid,
                        unsigned char card, int& outTarget); // 单牌决策

    // --- 移动生成 ---
    std::vector<AIMove> generateAllMoves(GameEngine& engine, int playerId);
    std::vector<AIMove> filterMoves(const std::vector<AIMove>& moves, int playerId);

    // --- Minimax ---
    float minimax(GameSnapshot& state, int depth, float alpha, float beta,
                  bool maximizing, int perspectivePid);
    float evaluate(const GameSnapshot& state, int perspectivePid);

    // --- 快照/模拟 ---
    static GameSnapshot snapshotFromEngine(GameEngine& engine);
    static GameSnapshot applyMove(const GameSnapshot& state, const AIMove& move);
    static bool isTerminal(const GameSnapshot& state);
    static bool isAlly(Identity self, Identity other);

    // --- 行为树 ---
    std::unique_ptr<BTNode> m_btRoot;
    void buildBT();

    // --- 评估权重 ---
    static constexpr float W_HP_ALLY   = 15.0f;
    static constexpr float W_HP_ENEMY  = 12.0f;
    static constexpr float W_EQUIP     = 3.0f;
    static constexpr float W_HAND_PEACH = 8.0f;
    static constexpr float W_HAND_KILL  = 3.0f;
    static constexpr float W_HAND_DODGE = 2.0f;
    static constexpr float W_HAND_WUXIE = 5.0f;
    static constexpr float W_HAND_DISRUPT = 4.0f;
    static constexpr float W_HAND_AOE   = 4.0f;
    static constexpr float W_HAND_DRAW  = 5.0f;
    static constexpr float W_PLAYER_COUNT = 15.0f;
    static constexpr float W_POSITION   = 3.0f;
};
