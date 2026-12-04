#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "core/cards.h"
#include "core/characters.h"
#include "core/rng.h"

namespace pig {

using PlayerId         = uint8_t;
constexpr PlayerId kNoPlayer = 0;
using OptionalPlayerId = std::optional<PlayerId>;

enum class MatchMode : uint8_t {
    Classic    = 0,
    TeamBattle = 1
};

enum class TeamId : uint8_t {
    None = 0,
    Red  = 1,
    Blue = 2
};

enum Identity : uint8_t {
    ID_MP = 0, // 主猪
    ID_ZP = 1, // 忠猪
    ID_FP = 2, // 反猪
    ID_NJ = 3  // 内奸
};

inline const char* identityName(Identity id) {
    switch (id) {
        case ID_MP: return "主猪";
        case ID_ZP: return "忠猪";
        case ID_FP: return "反猪";
        case ID_NJ: return "内奸";
    }
    return "";
}

inline const char* teamName(TeamId t) {
    switch (t) {
        case TeamId::Red:  return "红队";
        case TeamId::Blue: return "蓝队";
        default:           return "无";
    }
}

enum class TurnPhase : uint8_t {
    Start = 0,
    Draw  = 1,
    Play  = 2,
    End   = 3
};

enum class MatchTermination : uint8_t {
    Ongoing          = 0,
    Normal           = 1,
    RoundLimit       = 2,
    AbortedByStepCap = 3
};

struct MatchConfig {
    uint64_t  matchId             = 1;
    MatchMode mode                = MatchMode::Classic;
    uint64_t  masterSeed          = 20260518ULL;
    int       playerCount         = 8;     // Classic: 5..10; TeamBattle: 10
    int       maxRounds           = 60;    // Classic: 60; TeamBattle: 20
    int       maxSteps            = 30000; // Classic: 30000; TeamBattle: 50000
    bool      useFixedCharacters  = false;
    std::array<PigCharacter, kMaxPlayers> fixedCharacters{};
    bool      useFixedIdentities  = false;
    std::array<Identity, kMaxPlayers> fixedIdentities{};
    bool      useFixedTeamOrder   = false; // true = fixedCharacters[0..4] Red, [5..9] Blue 不重排
    bool      silentLog           = false;
    bool      recordReplay        = false;
    bool      deterministicSearch = true;
};

enum class CommandType : uint8_t {
    StepPhase     = 0, // 推进非决策阶段（或由内置 AI 走一步）
    PlayCard      = 1, // 出牌（含转化出牌 asType）
    UseSkill      = 2, // 发动主动技能（导员请假条 / 嘉欣叫错了 / 早八闹钟 / 轻重）
    EndPlayPhase  = 3, // 主动结束出牌阶段
    RespondWuxie  = 4,
    RespondDodge  = 5,
    RespondKill   = 6,
    RespondPeach  = 7,
    Decline       = 8  // 响应阶段显式拒绝 / Pass
};

enum class SkillChoice : uint8_t {
    None          = 0,
    DaoyuanLeave  = 1, // 导员-请假条（弃♣奶人+禁杀）
    JiaxinDraw    = 2, // 嘉欣-叫错了（摸1）
    JiaxinDiscard = 3, // 嘉欣-叫错了（弃1）
    ZaobaAlarm    = 4, // 早八-闹钟（重铸X张）
    QingzhongDraw = 5, // 轻重-轻（红♠）
    QingzhongDrop = 6  // 轻重-重（黑♥）
};

struct GameCommand {
    CommandType      type            = CommandType::EndPlayPhase;
    PlayerId         actor           = kNoPlayer;
    CardId           cardId          = kNoCard;
    OptionalPlayerId target          = std::nullopt;
    OptionalPlayerId secondaryTarget = std::nullopt;
    char             asType          = 0; // 0 = 原牌型，'K'/'P' = 转化牌型
    SkillChoice      skill           = SkillChoice::None;

    bool operator==(const GameCommand& o) const {
        return type == o.type && actor == o.actor && cardId == o.cardId &&
               target == o.target && secondaryTarget == o.secondaryTarget &&
               asType == o.asType && skill == o.skill;
    }
};

enum class ActionOutcome : uint8_t {
    Applied  = 0, // 合法且已执行结算
    Negated  = 1, // 合法动作，但被无懈可击/嘉豪/困困等规则抵消（牌已消耗，不终止出牌阶段）
    Rejected = 2  // 非法动作，规则拒绝，GameState 逻辑状态完全不变
};

enum class RejectReason : uint8_t {
    None = 0,
    GameAlreadyOver,
    InvalidActor,
    ActorNotAlive,
    WrongPhaseOrTurn,
    CardNotInHand,
    InvalidCardType,
    InvalidTarget,
    FriendlyFireForbidden,
    OutOfRange,
    KillLimitReached,
    CannotKillDebuff,
    TargetImmuneFlipped,
    FullHpNoHeal,
    SkillConditionNotMet,
    SkillAlreadyUsed,
    NoValidEquipmentSlot,
    NoEligibleVictim,
    DuplicateChainTarget
};

enum class EventType : uint8_t {
    TurnStart = 0,
    Draw,
    Heal,
    Equip,
    PlayKill,
    Dodge,
    Duel,
    AreaSpell,
    Wuxie,
    Damage,
    LoseHp,
    Die,
    Dismantle,
    Steal,
    Garden,
    DelayedPlace,
    DelayedJudge,
    SkillTrigger,
    ChainLink,
    FireAttack,
    WineBuff,
    Discard,
    TurnEnd,
    MatchEnd,
    SystemInfo
};

struct GameEvent {
    uint64_t         seq              = 0;
    int              round            = 1;
    EventType        type             = EventType::SystemInfo;
    OptionalPlayerId actor            = std::nullopt;
    OptionalPlayerId target           = std::nullopt;
    CardId           cardId           = kNoCard;
    int              amount           = 0;
    std::string      skillTag;
    std::string      text;
    bool             isFriendlySplash = false; // 合法 AOE / 铁索连环产生的友军溅射标记

    bool hasArrow() const {
        return type == EventType::PlayKill || type == EventType::Duel ||
               type == EventType::Damage || type == EventType::Dodge ||
               type == EventType::Dismantle || type == EventType::Steal ||
               type == EventType::FireAttack || type == EventType::ChainLink;
    }
};

struct CommandResult {
    ActionOutcome          outcome      = ActionOutcome::Rejected;
    RejectReason           rejectReason = RejectReason::None;
    std::vector<GameEvent> events;
};

enum class ResponseKind : uint8_t {
    Wuxie    = 0,
    Dodge    = 1,
    DuelKill = 2,
    AoeKill  = 3,
    AoeDodge = 4,
    DyingPeach = 5,
    KunkunWake = 6
};

struct ResponseContext {
    ResponseKind     kind            = ResponseKind::Wuxie;
    OptionalPlayerId source          = std::nullopt;
    PlayerId         subject         = kNoPlayer; // 被锦囊指定或濒死/被杀对象
    CardId           triggerCard     = kNoCard;
    bool             wuxieHelpTarget = true;      // true=帮subject抵消负面, false=反subject
    bool             undodgeable     = false;
};

// 公开可见的玩家视图（不含隐藏手牌和未亮明身份）
struct PlayerPublicView {
    PlayerId     id            = kNoPlayer;
    TeamId       team          = TeamId::None;
    int          teamSlot      = 0; // 1..5 in TeamBattle, 0 otherwise
    PigCharacter character     = CHAR_NONE;
    bool         alive         = false;
    bool         flipped       = false;
    int          hp            = 0;
    int          maxHp         = 0;
    int          handCount     = 0;
    CardId       weapon        = kNoCard;
    CardId       armor         = kNoCard;
    CardId       mountP1       = kNoCard;
    CardId       mountM1       = kNoCard;
    CardId       delayed       = kNoCard;
    bool         wineBuff      = false;
    bool         cannotKill    = false;
    OptionalPlayerId chainedWith = std::nullopt;
    bool         isLord        = false; // 仅主猪公开
    bool         revealedLoyal = false;
    bool         revealedRebel = false;
    bool         markedAntiMp  = false;
    int          killUsed      = 0;
    int          turnCount     = 0;
    int          damageDealt   = 0;
    int          skillDraws    = 0;
    bool         firstPeach    = true;
    bool         shijiahaoUsed = false;
    bool         jiaxinUsed    = false;
    bool         qingjiaUsed   = false;
    bool         alarmUsed     = false;
};

// AI 严格受限视野（编译期杜绝读取他家暗手牌、未亮明身份与抽牌堆顺序）
struct PlayerObservation {
    MatchMode                    mode          = MatchMode::Classic;
    int                          round         = 1;
    int                          maxRounds     = 60;
    TurnPhase                    phase         = TurnPhase::Start;
    PlayerId                     viewerId      = kNoPlayer;
    Identity                     viewerIdentity = ID_ZP; // 仅自己知道自己的真实身份
    TeamId                       viewerTeam    = TeamId::None;
    int                          playerCount   = 0;
    int                          drawPileCount = 0;
    std::vector<CardId>          viewerHand;           // 仅自己手牌
    std::vector<CardId>          publicDiscardPile;    // 公开弃牌堆（可统计剩余未知牌分布）
    std::vector<PlayerPublicView> players;             // 1..playerCount 按序
    std::array<std::array<int, kMaxPlayers + 1>, kMaxPlayers + 1> distanceMatrix{};
    std::array<int, kMaxPlayers + 1> attackRanges{};
    std::array<PlayerId, 5>      redSlots{};
    std::array<PlayerId, 5>      blueSlots{};
};

// 供 UI 观战层只读渲染的完整画面快照（上帝视角展示手牌/身份，但绝不可修改核心状态）
struct PlayerSnapshotView {
    PlayerPublicView    pub;
    Identity            identity = ID_ZP;
    std::vector<CardId> hand;
    int                 accumKills  = 0;
    int                 accumDamage = 0;
    int                 accumCards  = 0;
    int                 accumRounds = 0;
};

struct GameSnapshot {
    uint64_t                      matchId       = 0;
    MatchMode                     mode          = MatchMode::Classic;
    uint64_t                      masterSeed    = 0;
    int                           round         = 1;
    int                           maxRounds     = 60;
    int                           totalSteps    = 0;
    TurnPhase                     phase         = TurnPhase::Start;
    PlayerId                      currentPlayer = kNoPlayer;
    MatchTermination              termination   = MatchTermination::Ongoing;
    bool                          isDraw        = false;
    TeamId                        winnerTeam    = TeamId::None;
    std::string                   resultText;
    int                           drawPileSize    = 0;
    int                           discardPileSize = 0;
    std::vector<CardId>           pilePreview; // 最多前 3 张
    std::array<PlayerId, 5>       redSlots{};
    std::array<PlayerId, 5>       blueSlots{};
    std::vector<PlayerSnapshotView> players;
    std::vector<std::string>      recentLog;
};

struct PlayerMatchStats {
    PlayerId     id          = kNoPlayer;
    PigCharacter character   = CHAR_NONE;
    Identity     identity    = ID_ZP;
    TeamId       team        = TeamId::None;
    bool         alive       = false;
    int          hp          = 0;
    int          accumKills  = 0;
    int          accumDamage = 0;
    int          accumCards  = 0;
    int          accumRounds = 0;
};

struct MatchResult {
    uint64_t         matchId        = 0;
    MatchMode        mode           = MatchMode::Classic;
    uint64_t         masterSeed     = 0;
    MatchTermination termination    = MatchTermination::Ongoing;
    bool             isDraw         = false;
    TeamId           winnerTeam     = TeamId::None;
    std::string      winnerLabel;
    int              roundsPlayed   = 0;
    int              totalSteps     = 0;
    uint64_t         finalStateHash = 0;
    std::vector<PlayerMatchStats> playerStats;
};

} // namespace pig
