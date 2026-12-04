#pragma once
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "core/card_zones.h"
#include "core/rng.h"
#include "core/types.h"

namespace pig {

struct PlayerState {
    PlayerId         id              = kNoPlayer;
    Identity         identity        = ID_ZP;
    TeamId           team            = TeamId::None;
    int              teamSlot        = 0; // 1..5 in TeamBattle
    PigCharacter     character       = CHAR_NONE;
    bool             alive           = true;
    bool             flipped         = false;
    int              hp              = 4;
    int              maxHp           = 4;

    bool             revealedLoyal   = false;
    bool             revealedRebel   = false;
    bool             markedAntiMp    = false;

    int              killUsed        = 0;
    int              damageDealt     = 0;
    int              damageTaken     = 0;
    int              skillDraws      = 0;    // 脆皮猪本回合受击摸牌数(限2)
    bool             firstPeach      = true; // 舔芋猪真香
    int              turnCount       = 0;    // 早八猪回合计数
    bool             cannotKill      = false;// 导员请假条禁杀
    bool             baofojiaoUsed   = false;// 期末猪抱佛脚
    bool             shijiahaoUsed   = false;// 嘉豪/嘉欣每轮限一次
    bool             jiaxinUsed      = false;// 嘉欣叫错了每回合限一次
    bool             qingjiaUsed     = false;// 导员请假条每回合限一次
    bool             alarmUsed       = false;// 早八闹钟每回合限一次
    bool             roundStartDraw  = false;// 导员收到每轮摸1标记
    bool             wineBuff        = false;// 酒: 下一张杀伤害+1
    OptionalPlayerId chainedWith     = std::nullopt;

    // 跨回合统计
    int              accumKills      = 0;
    int              accumDamage     = 0;
    int              accumCards      = 0;
    int              accumRounds     = 0;
};

struct GameState {
    MatchConfig              config{};
    int                      playerCount       = 0;
    std::vector<PlayerState> players; // 0-based 存储，始终通过 player(PlayerId) 校验访问
    CardZoneRegistry         zones;
    std::mt19937_64          gameRng;

    uint64_t                 nextEventSeq      = 1;
    int                      round             = 1;
    int                      totalSteps        = 0;
    TurnPhase                phase             = TurnPhase::Start;
    PlayerId                 currentPlayer     = kNoPlayer;

    bool                     drawPhaseEntered  = false;
    int                      pendingDraws      = 0;
    bool                     skipPlayPhase     = false;

    // 5v5 团战阵型与轮转
    std::array<PlayerId, 5>  redSlots{};
    std::array<PlayerId, 5>  blueSlots{};
    std::vector<PlayerId>    turnOrder;
    size_t                   turnOrderIdx      = 0;
    bool                     redFirst          = true;

    MatchTermination         termination       = MatchTermination::Ongoing;
    MatchResult              result{};
    std::vector<std::string> recentLog;

    bool isValidPlayer(PlayerId pid) const {
        return pid >= 1 && static_cast<int>(pid) <= playerCount &&
               static_cast<size_t>(pid - 1) < players.size();
    }

    PlayerState& player(PlayerId pid) {
        return players.at(static_cast<size_t>(pid - 1));
    }

    const PlayerState& player(PlayerId pid) const {
        return players.at(static_cast<size_t>(pid - 1));
    }

    PlayerState* tryPlayer(PlayerId pid) {
        return isValidPlayer(pid) ? &players[static_cast<size_t>(pid - 1)] : nullptr;
    }

    const PlayerState* tryPlayer(PlayerId pid) const {
        return isValidPlayer(pid) ? &players[static_cast<size_t>(pid - 1)] : nullptr;
    }

    bool isAlive(PlayerId pid) const {
        const PlayerState* p = tryPlayer(pid);
        return p != nullptr && p->alive;
    }

    bool isGameOver() const {
        return termination != MatchTermination::Ongoing;
    }
};

} // namespace pig
