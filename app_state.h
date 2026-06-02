// ====================================================================
//  app_state.h — 全局状态容器、动画结构、颜色常量
// ====================================================================
#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <deque>

#include "game_engine.h"
#include "cards.h"
#include "team_battle.h"
#include "runtime_context.h"
#include "betting_system.h"
#include "settlement.h"

using namespace Gdiplus;

// ==================== 控件 ID ====================
enum { ID_BTN_PLAY = 1001, ID_BTN_STEP, ID_BTN_RESET, ID_SLIDER };

// ==================== 常量 ====================
constexpr const char* APP_VERSION = "v1.71";
constexpr double CARD_W      = 92.0;
constexpr double CARD_H      = 108.0;
constexpr int    TIMER_ID    = 1;
constexpr int    ANIM_FPS    = 30;
constexpr int    ANIM_TIMER  = 2;

// ==================== 动画结构 ====================
struct FlyArrow {
    int    from, to;
    char   card;
    ULONGLONG birth;
    int    lifeMs = 1500;
};

struct CenterCard {
    char   card;
    ULONGLONG birth;
    int    lifeMs = 1400;
};

// ==================== 全局状态容器 ====================
struct AppState {
    AppState();

    GameEngine engine;

    HWND hMain = nullptr, hBtnPlay = nullptr, hBtnStep = nullptr, hBtnReset = nullptr;
    HWND hSlider = nullptr, hStatus = nullptr, hSpeedLabel = nullptr, hSpeedLbl = nullptr;
    HWND hToolbar = nullptr;
    int  toolbarH = 44;

    // 布局缓存
    double cx = 0, cy = 0, radius = 200, playerR = 42.0;
    double fontScale = 1.0;
    std::vector<PointF> posf;

    // 动画缓存
    std::vector<FlyArrow>   arrows;
    std::vector<CenterCard> cards;

    // 运行状态
    bool     running  = false;
    int      speedMs  = 800;
    int      hoverPlayer = 0;
    ActionInfo lastAction;
    ULONGLONG  lastActionTime = 0;

    TeamBattleEngine teamBattle;
    GameRuntimeContext runtime;
    GameMode& mode;
    bool&     devMode;            // 开发者模式
    bool      showStats = false;  // P键切换胜率面板
    OddsCalculator  odds;
    BattleTitle     battleTitle;
    int             playerCoins = 10000;
    int             redPool = 0;
    int             bluePool = 0;
    int             playerBetAmt = 0;
    Team            playerPick = TEAM_RED;
    bool            bettingPhase = false;
    int             betInputAmount = 500;
    bool            battleSettled = false;
    // 胜率统计（扩展版）
    int charWins[13]     = {0};  // 胜利次数
    int charGames[13]    = {0};  // 出场次数
    int charSurvive[13]  = {0};  // 存活到胜利
    int charKills[13]    = {0};  // 击杀数
    int charDamage[13]   = {0};  // 总伤害量
    int charRounds[13]   = {0};  // 参战回合数
    int charCards[13]    = {0};  // 出牌数（含伤害牌）
    int redWins = 0;             // 红队先手胜利次数
    int blueWins = 0;            // 蓝队后手胜利次数
    int totalGames = 0;          // 总局数

    // GDI+
    ULONG_PTR gdiToken = 0;

    // 颜色 — 暗夜极简
    // 背景层次
    inline static const Color COL_BG       = Color(13,  17,  23);   // #0d1117 base
    inline static const Color COL_TABLE    = Color(22,  27,  34);   // #161b22 surface
    inline static const Color COL_ELEVATED = Color(33,  38,  45);   // #21262d elevated
    inline static const Color COL_BORDER   = Color(48,  54,  61);   // #30363d border
    inline static const Color COL_BORDER_HI= Color(72,  79,  88);   // #484f58 border-high
    // 文字
    inline static const Color COL_TEXT_PRIMARY   = Color(240, 246, 252); // #f0f6fc
    inline static const Color COL_TEXT_SECONDARY = Color(201, 209, 217); // #c9d1d9
    inline static const Color COL_TEXT_MUTED     = Color(139, 148, 158); // #8b949e
    // 功能色 — 霓虹
    inline static const Color COL_LORD    = Color(233, 69,  96);   // #e94560 主公/伤害
    inline static const Color COL_LOYAL   = Color(22,  199, 154);  // #16c79a 忠臣/治疗
    inline static const Color COL_REBEL   = Color(15,  52,  96);   // #0f3460 反贼
    inline static const Color COL_SPY     = Color(233, 168, 32);   // #e9a820 内奸
    inline static const Color COL_TRICK   = Color(83,  52,  131);  // #533483 锦囊
    // 兼容旧引用（避免大规模改名，后续任务逐步迁移）
    inline static const Color COL_RIM     = COL_BORDER;
    inline static const Color COL_WHITE   = COL_TEXT_PRIMARY;
    inline static const Color COL_RED     = COL_LORD;
    inline static const Color COL_GREEN   = COL_LOYAL;
    inline static const Color COL_BLUE    = COL_REBEL;
    inline static const Color COL_YELLOW  = COL_SPY;
    inline static const Color COL_ORANGE  = Color(255, 150, 50);
    inline static const Color COL_PURPLE  = COL_TRICK;
    inline static const Color COL_GRAY    = COL_TEXT_MUTED;
    inline static const Color COL_DARK    = Color(48,  54,  61);
};

inline AppState::AppState()
    : mode(runtime.mode),
      devMode(runtime.devMode) {
    runtime.teamBattle = &teamBattle;
}

extern AppState* g_app;  // 全局单例

// ==================== 工具函数 ====================
inline ULONGLONG nowMs() { return GetTickCount64(); }

inline Color gdiCardColor(unsigned char c) {
    CardColor cc = cardColor(c);
    return Color(cc.r, cc.g, cc.b);
}

inline Color idColor(Identity id) {
    switch (id) {
        case ID_MP: return AppState::COL_LORD;
        case ID_ZP: return AppState::COL_LOYAL;
        case ID_FP: return AppState::COL_REBEL;
        case ID_NJ: return AppState::COL_SPY;
    }
    return AppState::COL_TEXT_MUTED;
}
