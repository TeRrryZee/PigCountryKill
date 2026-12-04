#include "ui/ui_layout.h"

#include <algorithm>
#include <cmath>

namespace pig::ui {

namespace {
constexpr float kPi = 3.14159265358979323846f;
}

float UILayout::pxToDip(int px, float dpiScale) {
    const float s = (dpiScale > 0.1f) ? dpiScale : 1.0f;
    return static_cast<float>(px) / s;
}

int UILayout::dipToPx(float dip, float dpiScale) {
    const float s = (dpiScale > 0.1f) ? dpiScale : 1.0f;
    return static_cast<int>(std::lround(dip * s));
}

int UILayout::speedMsFromDipX(float dipX) const {
    if (speedSliderTrack.w <= 1.0f) return kSpeedMinMs;
    const float frac = std::clamp((dipX - speedSliderTrack.x) / speedSliderTrack.w, 0.0f, 1.0f);
    const int val = kSpeedMinMs + static_cast<int>(std::lround(frac * static_cast<float>(kSpeedMaxMs - kSpeedMinMs)));
    return std::clamp(val, kSpeedMinMs, kSpeedMaxMs);
}

float UILayout::dipXFromSpeedMs(int speedMs) const {
    const int clamped = std::clamp(speedMs, kSpeedMinMs, kSpeedMaxMs);
    const float frac = static_cast<float>(clamped - kSpeedMinMs) / static_cast<float>(kSpeedMaxMs - kSpeedMinMs);
    return speedSliderTrack.x + frac * speedSliderTrack.w;
}

void UILayout::compute(float windowWidthDip, float windowHeightDip, float dpiScaleIn,
                       MatchMode mode, int playerCount, bool showBettingDock, bool showModal) {
    widthDip          = std::max(kMinWindowWidthDip, windowWidthDip);
    heightDip         = std::max(kMinWindowHeightDip, windowHeightDip);
    dpiScale          = (dpiScaleIn > 0.1f) ? dpiScaleIn : 1.0f;
    compact           = (widthDip < 1140.0f || heightDip < 720.0f);
    activePlayerCount = std::clamp(playerCount, 5, static_cast<int>(kMaxPlayers));

    hitZones.clear();
    for (auto& rc : playerCards) rc = RectDip{};

    const float topH    = compact ? 48.0f : 54.0f;
    const float bottomH = compact ? 50.0f : 56.0f;
    const float pad     = compact ? 8.0f : 12.0f;

    topBar    = { 0.0f, 0.0f, widthDip, topH };
    bottomBar = { 0.0f, heightDip - bottomH, widthDip, bottomH };

    const float bodyY = topH;
    const float bodyH = heightDip - topH - bottomH;
    const float sideW = std::clamp(widthDip * 0.255f, 240.0f, 356.0f);

    arenaRect   = { 0.0f, bodyY, widthDip - sideW, bodyH };
    sidebarRect = { arenaRect.right(), bodyY, sideW, bodyH };
    logViewport = { sidebarRect.x + 10.0f, sidebarRect.y + 40.0f,
                    sidebarRect.w - 20.0f, std::max(60.0f, sidebarRect.h - 50.0f) };

    // ==================== 顶部栏控件布局 ====================
    {
        const float btnH = compact ? 28.0f : 32.0f;
        const float btnY = (topH - btnH) * 0.5f;
        float x = pad;

        // 左侧品牌宽度预留
        x += compact ? 136.0f : 164.0f;

        const float tabW = compact ? 74.0f : 88.0f;
        hitZones.push_back({ HitId::TabClassic,    { x, btnY, tabW, btnH }, 0 });
        x += tabW + 4.0f;
        hitZones.push_back({ HitId::TabTeamBattle, { x, btnY, tabW + 8.0f, btnH }, 1 });
        x += tabW + 16.0f;

        if (mode == MatchMode::Classic) {
            const float stepBtnW = 24.0f;
            hitZones.push_back({ HitId::BtnPlayerCountMinus, { x, btnY, stepBtnW, btnH }, -1 });
            x += stepBtnW + 44.0f;
            hitZones.push_back({ HitId::BtnPlayerCountPlus,  { x, btnY, stepBtnW, btnH }, +1 });
            x += stepBtnW + 10.0f;
        }

        const float aiBtnW = compact ? 74.0f : 86.0f;
        hitZones.push_back({ HitId::BtnAiPolicyCycle, { x, btnY, aiBtnW, btnH }, 0 });

        // 右侧工具按钮（从右往左排布防止与中间状态胶囊重叠）
        float rx = widthDip - pad;
        const float devW = compact ? 56.0f : 64.0f;
        rx -= devW;
        hitZones.push_back({ HitId::BtnDevMode, { rx, btnY, devW, btnH }, 0 });

        const float repW = compact ? 52.0f : 60.0f;
        rx -= (repW + 6.0f);
        hitZones.push_back({ HitId::BtnExportReplay, { rx, btnY, repW, btnH }, 0 });

        const float statW = compact ? 56.0f : 66.0f;
        rx -= (statW + 6.0f);
        hitZones.push_back({ HitId::BtnStatsModal, { rx, btnY, statW, btnH }, 0 });

        const float reliefW = compact ? 78.0f : 90.0f;
        rx -= (reliefW + 8.0f);
        hitZones.push_back({ HitId::BtnClaimRelief, { rx, btnY, reliefW, btnH }, 0 });
    }

    // ==================== 底部控制栏布局 ====================
    {
        const float btnH = compact ? 30.0f : 34.0f;
        const float btnY = bottomBar.y + (bottomH - btnH) * 0.5f;
        float x = pad;

        const float playW  = compact ? 86.0f : 98.0f;
        const float stepW  = compact ? 66.0f : 76.0f;
        const float resetW = compact ? 66.0f : 76.0f;

        hitZones.push_back({ HitId::BtnPlayPause, { x, btnY, playW, btnH }, 0 });
        x += playW + 8.0f;
        hitZones.push_back({ HitId::BtnStep, { x, btnY, stepW, btnH }, 0 });
        x += stepW + 8.0f;
        hitZones.push_back({ HitId::BtnReset, { x, btnY, resetW, btnH }, 0 });
        x += resetW + 22.0f;

        // 右侧刷新按钮
        const float reloadW = compact ? 86.0f : 96.0f;
        const RectDip reloadRc = { widthDip - pad - reloadW, btnY, reloadW, btnH };
        hitZones.push_back({ HitId::BtnReloadAssets, reloadRc, 0 });

        // 速度滑块轨道（保证足够宽以使 1..2000ms 量化精度平滑可控）
        const float labelSpace = compact ? 156.0f : 196.0f;
        const float availW = std::max(140.0f, reloadRc.x - labelSpace - x - 16.0f);
        const float trackW = std::min(340.0f, availW);
        const float trackH = 6.0f;
        const float trackY = bottomBar.centerY() - trackH * 0.5f;
        speedSliderTrack = { x + 44.0f, trackY, trackW, trackH };
        speedSliderHit   = { speedSliderTrack.x - 10.0f, bottomBar.y + 6.0f,
                             speedSliderTrack.w + 20.0f, bottomH - 12.0f };
        hitZones.push_back({ HitId::SliderSpeed, speedSliderHit, 0 });
    }

    // ==================== 战桌玩家席位布局 ====================
    if (mode == MatchMode::TeamBattle) {
        activePlayerCount = 10;
        const float marginX = compact ? 12.0f : 18.0f;
        const float marginY = compact ? 10.0f : 14.0f;
        const float gapY    = compact ? 6.0f : 9.0f;

        const float cardW = std::clamp(arenaRect.w * 0.255f, 174.0f, 246.0f);
        const float usableH = arenaRect.h - marginY * 2.0f - gapY * 4.0f;
        const float cardH = std::max(72.0f, usableH / 5.0f);

        const float leftX  = arenaRect.x + marginX;
        const float rightX = arenaRect.right() - marginX - cardW;

        for (int i = 0; i < 5; ++i) {
            const float cy = arenaRect.y + marginY + static_cast<float>(i) * (cardH + gapY);
            playerCards[i + 1] = { leftX,  cy, cardW, cardH };
            playerCards[i + 6] = { rightX, cy, cardW, cardH };
            hitZones.push_back({ static_cast<HitId>(static_cast<uint16_t>(HitId::PlayerCardBase) + i + 1),
                                 playerCards[i + 1], i + 1 });
            hitZones.push_back({ static_cast<HitId>(static_cast<uint16_t>(HitId::PlayerCardBase) + i + 6),
                                 playerCards[i + 6], i + 6 });
        }

        const float centerX = leftX + cardW + (compact ? 10.0f : 16.0f);
        const float centerW = std::max(220.0f, rightX - centerX - (compact ? 10.0f : 16.0f));
        centerStage = { centerX, arenaRect.y + marginY, centerW, arenaRect.h - marginY * 2.0f };

        // 4 条限流弹幕轨道（位于中央舞台顶部区域）
        const float laneH = 26.0f;
        for (int l = 0; l < kDanmakuLaneCount; ++l) {
            danmakuLanes[static_cast<size_t>(l)] = {
                centerStage.x,
                centerStage.y + 42.0f + static_cast<float>(l) * (laneH + 4.0f),
                centerStage.w,
                laneH
            };
        }

        deckWidget = { centerStage.centerX() - 92.0f, centerStage.y + 8.0f, 184.0f, 30.0f };

        // 5v5 押注面板（位于中央舞台中下部）
        const float betH = std::min(278.0f, centerStage.h * 0.62f);
        bettingPanel = {
            centerStage.x,
            centerStage.bottom() - betH,
            centerStage.w,
            betH
        };

        if (showBettingDock) {
            const float bx = bettingPanel.x + 12.0f;
            const float bw = bettingPanel.w - 24.0f;
            const float sideBtnW = (bw - 12.0f) / 3.0f;
            const float sideBtnY = bettingPanel.y + 72.0f;
            const float sideBtnH = compact ? 42.0f : 48.0f;

            hitZones.push_back({ HitId::BetSideRed,  { bx, sideBtnY, sideBtnW, sideBtnH }, 1 });
            hitZones.push_back({ HitId::BetSideBlue, { bx + sideBtnW + 6.0f, sideBtnY, sideBtnW, sideBtnH }, 2 });
            hitZones.push_back({ HitId::BetSideDraw, { bx + (sideBtnW + 6.0f) * 2.0f, sideBtnY, sideBtnW, sideBtnH }, 3 });

            const float chipW = (bw - 18.0f) / 4.0f;
            const float chipY = sideBtnY + sideBtnH + 10.0f;
            const float chipH = compact ? 28.0f : 32.0f;
            hitZones.push_back({ HitId::BetChip100,   { bx, chipY, chipW, chipH }, 100 });
            hitZones.push_back({ HitId::BetChip500,   { bx + (chipW + 6.0f), chipY, chipW, chipH }, 500 });
            hitZones.push_back({ HitId::BetChip1000,  { bx + (chipW + 6.0f) * 2.0f, chipY, chipW, chipH }, 1000 });
            hitZones.push_back({ HitId::BetChipAllIn, { bx + (chipW + 6.0f) * 3.0f, chipY, chipW, chipH }, -1 });

            const float actY = chipY + chipH + 12.0f;
            const float actH = compact ? 34.0f : 38.0f;
            const float confirmW = bw * 0.56f;
            const float startW   = bw - confirmW - 8.0f;
            hitZones.push_back({ HitId::BetBtnConfirm,  { bx, actY, confirmW, actH }, 0 });
            hitZones.push_back({ HitId::BetBtnStartNow, { bx + confirmW + 8.0f, actY, startW, actH }, 0 });
        }
    } else {
        // 经典模式：5..10 人自适应环形八角战桌（零重叠校验）
        const float cardW = (activePlayerCount >= 9)
                                ? std::clamp(arenaRect.w * 0.195f, 138.0f, 182.0f)
                                : std::clamp(arenaRect.w * 0.210f, 148.0f, 192.0f);
        const float cardH = (activePlayerCount >= 9)
                                ? std::clamp(arenaRect.h * 0.178f, 84.0f, 108.0f)
                                : std::clamp(arenaRect.h * 0.196f, 92.0f, 118.0f);

        const float padX = 14.0f;
        const float padY = 12.0f;
        const float rx   = std::max(120.0f, (arenaRect.w - cardW) * 0.5f - padX);
        const float ry   = std::max(110.0f, (arenaRect.h - cardH) * 0.5f - padY);
        const float cx   = arenaRect.centerX();
        const float cy   = arenaRect.centerY();

        // 1 号位（主猪）固定在顶部正中，顺时针排列
        for (int i = 0; i < activePlayerCount; ++i) {
            const float angle = -kPi * 0.5f + (2.0f * kPi * static_cast<float>(i)) /
                                static_cast<float>(activePlayerCount);
            const float px = cx + rx * std::cos(angle) - cardW * 0.5f;
            const float py = cy + ry * std::sin(angle) - cardH * 0.5f;
            const RectDip rc = {
                std::clamp(px, arenaRect.x + 6.0f, arenaRect.right() - cardW - 6.0f),
                std::clamp(py, arenaRect.y + 6.0f, arenaRect.bottom() - cardH - 6.0f),
                cardW,
                cardH
            };
            playerCards[static_cast<size_t>(i + 1)] = rc;
            hitZones.push_back({ static_cast<HitId>(static_cast<uint16_t>(HitId::PlayerCardBase) + i + 1),
                                 rc, i + 1 });
        }

        const float stageW = std::min(320.0f, rx * 1.1f);
        const float stageH = std::min(210.0f, ry * 1.0f);
        centerStage = { cx - stageW * 0.5f, cy - stageH * 0.5f, stageW, stageH };
        deckWidget  = { cx - 96.0f, centerStage.y + 6.0f, 192.0f, 30.0f };
        bettingPanel = RectDip{};
        for (auto& l : danmakuLanes) l = RectDip{};
    }

    // ==================== 模态弹窗布局 ====================
    const float modW = std::min(widthDip - 80.0f, 700.0f);
    const float modH = std::min(heightDip - 80.0f, 520.0f);
    modalRect = { (widthDip - modW) * 0.5f, (heightDip - modH) * 0.5f, modW, modH };

    if (showModal) {
        const float btnH = 34.0f;
        const float btnY = modalRect.bottom() - btnH - 16.0f;
        hitZones.push_back({ HitId::ModalClose,     { modalRect.right() - 126.0f, btnY, 108.0f, btnH }, 0 });
        hitZones.push_back({ HitId::ModalNextMatch, { modalRect.right() - 252.0f, btnY, 114.0f, btnH }, 0 });
    }
}

RectDip UILayout::computeInspectorRect(int playerId) const {
    const float w = compact ? 316.0f : 356.0f;
    const float h = compact ? 236.0f : 262.0f;

    float ix = arenaRect.centerX() - w * 0.5f;
    float iy = arenaRect.centerY() - h * 0.5f;

    if (playerId >= 1 && playerId <= activePlayerCount) {
        const RectDip& card = playerCards[static_cast<size_t>(playerId)];
        // 优先放在卡片偏中心一侧，避免遮挡目标本人并严格钳制在战桌内
        if (card.centerX() < arenaRect.centerX()) {
            ix = card.right() + 12.0f;
        } else {
            ix = card.x - w - 12.0f;
        }
        iy = card.centerY() - h * 0.5f;
    }

    ix = std::clamp(ix, arenaRect.x + 10.0f, std::max(arenaRect.x + 10.0f, arenaRect.right() - w - 10.0f));
    iy = std::clamp(iy, arenaRect.y + 10.0f, std::max(arenaRect.y + 10.0f, arenaRect.bottom() - h - 10.0f));
    return { ix, iy, std::min(w, arenaRect.w - 20.0f), std::min(h, arenaRect.h - 20.0f) };
}

HitZone UILayout::hitTest(float dipX, float dipY, bool modalOpen) const {
    if (modalOpen) {
        for (auto it = hitZones.rbegin(); it != hitZones.rend(); ++it) {
            if ((it->id == HitId::ModalClose || it->id == HitId::ModalNextMatch) &&
                it->rect.contains(dipX, dipY)) {
                return *it;
            }
        }
        return {};
    }

    for (auto it = hitZones.rbegin(); it != hitZones.rend(); ++it) {
        if (it->id == HitId::ModalClose || it->id == HitId::ModalNextMatch) continue;
        if (it->rect.contains(dipX, dipY)) {
            return *it;
        }
    }
    return {};
}

} // namespace pig::ui
