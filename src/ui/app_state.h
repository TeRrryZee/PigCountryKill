#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "ai/ai_engine.h"
#include "core/game_engine.h"
#include "core/types.h"
#include "team/betting_round.h"
#include "team/betting_system.h"
#include "team/settlement.h"
#include "team/team_battle.h"
#include "team/wallet_journal.h"
#include "ui/sim_scheduler.h"
#include "ui/ui_layout.h"

namespace pig::ui {

struct FlyArcAnim {
    PlayerId from   = kNoPlayer;
    PlayerId to     = kNoPlayer;
    CardId   cardId = kNoCard;
    EventType type  = EventType::PlayKill;
    double   ageSec = 0.0;
    double   lifeSec = 1.15;
    bool     isFriendlySplash = false;
};

struct FloatingPopupAnim {
    PlayerId    target  = kNoPlayer;
    std::string text;
    bool        isHeal  = false;
    bool        isSkill = false;
    double      ageSec  = 0.0;
    double      lifeSec = 1.10;
};

struct CenterCardAnim {
    CardId      cardId  = kNoCard;
    std::string caption;
    double      ageSec  = 0.0;
    double      lifeSec = 1.35;
};

struct ActiveDanmaku {
    int         lane    = 0;
    float       xNorm   = 1.0f; // 1.0(右入) -> -0.6(左出)
    float       speed   = 0.16f;
    std::string speaker;
    std::string text;
    BetChoice   choice  = BetChoice::None;
};

struct LogDisplayLine {
    EventType   type = EventType::SystemInfo;
    std::string text;
    bool        highlight = false;
};

enum class ActiveModal : uint8_t {
    None       = 0,
    Stats      = 1,
    Settlement = 2
};

// UI 只读渲染视图与交互状态（严禁在渲染层修改 GameState）
struct AppUiState {
    MatchMode    mode               = MatchMode::Classic;
    int          classicPlayerCount = 8;
    AIPolicyKind aiKind             = AIPolicyKind::Smart;
    bool         devMode            = false;
    bool         softwareRender     = false;

    uint64_t nextMatchId = 1;
    uint64_t nextSeed    = 20260518ULL;

    // 底层领域服务（唯一状态所有者归 GameEngine / TeamBattleSession / WalletJournal）
    GameEngine        classicEngine;
    TeamBattleSession teamSession;
    WalletJournal     wallet;
    StatsStore        stats;
    std::string       dataDir;

    // 每次引擎步进/初始化后刷新的只读快照（渲染层仅消费此快照）
    GameSnapshot snapshot;

    // 5v5 押注面板交互状态
    bool      bettingPhase      = false;
    double    bettingElapsedSec = 0.0;
    BetChoice selectedBetSide   = BetChoice::Red;
    int64_t   selectedStake     = 500;
    bool      teamFinalized     = false;
    double    devNextMatchPause = 0.0;

    MatchFinalizationReport lastFinalization;
    std::string             walWarningBanner;
    std::string             toastText;
    double                  toastAgeSec = 0.0;

    // 动画与弹幕
    std::vector<FlyArcAnim>        arcs;
    std::vector<FloatingPopupAnim> popups;
    std::vector<CenterCardAnim>    centerCards;
    std::vector<ActiveDanmaku>     danmaku;
    std::deque<DanmakuMsg>         danmakuQueue;
    double                         danmakuCooldownSec = 0.0;

    // 右侧可滚动战报列表
    std::vector<LogDisplayLine> logLines;
    float logScrollDip  = 0.0f;
    bool  autoFollowLog = true;

    // 悬浮 / 钉选角色、模态弹窗、滑块拖动
    int         hoverPlayer   = 0;
    int         pinnedPlayer  = 0;
    HitId       hoveredHit    = HitId::None;
    ActiveModal activeModal   = ActiveModal::None;
    bool        draggingSpeed = false;

    // 调度器与布局
    SimScheduler scheduler;
    UILayout     layout;

    // 渲染后端诊断
    bool   isHardwareActive  = true;
    double lastFrameMs       = 0.0;

    bool hasActiveAnimations() const {
        return !arcs.empty() || !popups.empty() || !centerCards.empty() ||
               !danmaku.empty() || !danmakuQueue.empty() || toastAgeSec > 0.0;
    }

    int inspectorPlayerId() const {
        return (pinnedPlayer > 0) ? pinnedPlayer : hoverPlayer;
    }
};

} // namespace pig::ui
