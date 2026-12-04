#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "core/types.h"

namespace pig::ui {

struct RectDip {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    float right()   const { return x + w; }
    float bottom()  const { return y + h; }
    float centerX() const { return x + w * 0.5f; }
    float centerY() const { return y + h * 0.5f; }

    bool contains(float px, float py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }

    bool overlaps(const RectDip& o) const {
        return (x < o.right() && right() > o.x && y < o.bottom() && bottom() > o.y);
    }
};

constexpr float kMinWindowWidthDip  = 960.0f;
constexpr float kMinWindowHeightDip = 640.0f;
constexpr int   kSpeedMinMs         = 1;
constexpr int   kSpeedMaxMs         = 2000;
constexpr int   kDanmakuLaneCount   = 4;

// 交互按钮/区域统一标识
enum class HitId : uint16_t {
    None = 0,
    // 顶部栏
    TabClassic,
    TabTeamBattle,
    BtnPlayerCountMinus,
    BtnPlayerCountPlus,
    BtnAiPolicyCycle,
    BtnClaimRelief,
    BtnStatsModal,
    BtnExportReplay,
    BtnDevMode,
    // 底部栏
    BtnPlayPause,
    BtnStep,
    BtnReset,
    SliderSpeed,
    BtnReloadAssets,
    // 5v5 押注面板
    BetSideRed,
    BetSideBlue,
    BetSideDraw,
    BetChip100,
    BetChip500,
    BetChip1000,
    BetChipAllIn,
    BetBtnConfirm,
    BetBtnStartNow,
    // 模态框
    ModalClose,
    ModalNextMatch,
    // 玩家卡片 (1..10)
    PlayerCardBase = 100
};

struct HitZone {
    HitId   id = HitId::None;
    RectDip rect{};
    int     param = 0; // 例如 playerId 1..10
};

struct UILayout {
    float widthDip  = 1360.0f;
    float heightDip = 840.0f;
    float dpiScale  = 1.0f;
    bool  compact   = false; // 窗口偏小（如 960x640）时自动启用紧凑字号与边距

    // 主分区
    RectDip topBar{};
    RectDip bottomBar{};
    RectDip arenaRect{};
    RectDip sidebarRect{};
    RectDip logViewport{};

    // 中心战桌 / 牌堆 / 押注面板 / 弹幕轨道
    RectDip centerStage{};
    RectDip deckWidget{};
    RectDip bettingPanel{};
    std::array<RectDip, kDanmakuLaneCount> danmakuLanes{};

    // 速度滑块精确轨道
    RectDip speedSliderTrack{};
    RectDip speedSliderHit{};

    // 玩家席位卡片（索引 1..10 有效）
    std::array<RectDip, kMaxPlayers + 1> playerCards{};
    int activePlayerCount = 8;

    // 模态弹窗区域
    RectDip modalRect{};

    // 顶部与底部所有可点控件
    std::vector<HitZone> hitZones;

    void compute(float windowWidthDip, float windowHeightDip, float dpiScaleIn,
                 MatchMode mode, int playerCount, bool showBettingDock, bool showModal);

    // 坐标/DPI 辅助与速度滑块精确映射
    static float pxToDip(int px, float dpiScale);
    static int   dipToPx(float dip, float dpiScale);

    int   speedMsFromDipX(float dipX) const;
    float dipXFromSpeedMs(int speedMs) const;

    // 计算角色详情浮窗位置，保证严格钳制在 arenaRect 内绝不裁切出界
    RectDip computeInspectorRect(int playerId) const;

    HitZone hitTest(float dipX, float dipY, bool modalOpen) const;
};

} // namespace pig::ui
