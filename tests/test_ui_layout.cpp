#include <array>
#include <cmath>
#include <iostream>
#include <string>

#include "ui/ui_layout.h"
#include "tests/test_harness.h"

namespace {

using namespace pig;
using namespace pig::ui;

void testLayoutMatrixAndNonOverlap() {
    struct Res { float w; float h; };
    const std::array<Res, 4> resolutions = {{
        { 960.0f,  640.0f },
        { 1150.0f, 780.0f },
        { 1360.0f, 840.0f },
        { 1920.0f, 1080.0f }
    }};
    const std::array<float, 4> dpiScales = { 1.0f, 1.25f, 1.5f, 2.0f };

    for (const auto& res : resolutions) {
        for (float scale : dpiScales) {
            // 1. Classic 5..10 人
            for (int pc = 5; pc <= 10; ++pc) {
                UILayout lay;
                lay.compute(res.w, res.h, scale, MatchMode::Classic, pc, false, false);

                PIG_CHECK(!lay.topBar.overlaps(lay.arenaRect), "topBar must not overlap arenaRect");
                PIG_CHECK(!lay.bottomBar.overlaps(lay.arenaRect), "bottomBar must not overlap arenaRect");
                PIG_CHECK(!lay.arenaRect.overlaps(lay.sidebarRect), "arenaRect must not overlap sidebarRect");

                for (int p = 1; p <= pc; ++p) {
                    const RectDip& c = lay.playerCards[static_cast<size_t>(p)];
                    PIG_CHECK(c.w >= 110.0f && c.h >= 70.0f, "classic card size must remain legible");
                    PIG_CHECK(c.x >= lay.arenaRect.x && c.right() <= lay.arenaRect.right() + 0.5f &&
                              c.y >= lay.arenaRect.y && c.bottom() <= lay.arenaRect.bottom() + 0.5f,
                              "classic card #" + std::to_string(p) + " must stay inside arenaRect");

                    // 角色详情卡必须严格钳制在 arenaRect 内
                    const RectDip insp = lay.computeInspectorRect(p);
                    PIG_CHECK(insp.x >= lay.arenaRect.x && insp.right() <= lay.arenaRect.right() + 0.5f &&
                              insp.y >= lay.arenaRect.y && insp.bottom() <= lay.arenaRect.bottom() + 0.5f,
                              "inspector drawer must stay strictly inside arenaRect");
                }
            }

            // 2. 5v5 团战（押注开放态与战斗态）
            for (bool bettingOpen : { true, false }) {
                UILayout lay;
                lay.compute(res.w, res.h, scale, MatchMode::TeamBattle, 10, bettingOpen, false);

                for (int p = 1; p <= 10; ++p) {
                    const RectDip& c = lay.playerCards[static_cast<size_t>(p)];
                    PIG_CHECK(c.w >= 160.0f && c.h >= 70.0f, "5v5 card legible at all resolutions");
                    PIG_CHECK(c.x >= lay.arenaRect.x && c.right() <= lay.arenaRect.right() + 0.5f &&
                              c.y >= lay.arenaRect.y && c.bottom() <= lay.arenaRect.bottom() + 0.5f,
                              "5v5 card inside arenaRect");
                    PIG_CHECK(!c.overlaps(lay.centerStage), "5v5 cards must never overlap centerStage");
                }

                // 任意两张 5v5 角色卡均不得重叠
                for (int a = 1; a <= 10; ++a) {
                    for (int b = a + 1; b <= 10; ++b) {
                        PIG_CHECK(!lay.playerCards[static_cast<size_t>(a)].overlaps(
                                      lay.playerCards[static_cast<size_t>(b)]),
                                  "5v5 player cards must not overlap each other");
                    }
                }

                // 押注面板与 4 条弹幕轨道均须位于 centerStage 内
                if (bettingOpen) {
                    PIG_CHECK(lay.bettingPanel.x >= lay.centerStage.x - 0.5f &&
                              lay.bettingPanel.right() <= lay.centerStage.right() + 0.5f &&
                              lay.bettingPanel.bottom() <= lay.centerStage.bottom() + 0.5f,
                              "bettingPanel must stay within centerStage");
                    for (int l = 0; l < kDanmakuLaneCount; ++l) {
                        const RectDip& ln = lay.danmakuLanes[static_cast<size_t>(l)];
                        PIG_CHECK(ln.w > 100.0f && ln.h >= 20.0f, "danmaku lane valid");
                    }
                }
            }
        }
    }
}

void testSpeedSliderPixelQuantizationAndDpiMapping() {
    for (float width : { 960.0f, 1150.0f, 1360.0f, 1920.0f }) {
        UILayout lay;
        lay.compute(width, 720.0f, 1.0f, MatchMode::Classic, 8, false, false);

        const RectDip& trk = lay.speedSliderTrack;
        PIG_CHECK(trk.w >= 140.0f, "slider track wide enough for smooth dragging");

        // 端点精确性
        PIG_CHECK(lay.speedMsFromDipX(trk.x) == kSpeedMinMs, "left edge maps exactly to 1ms");
        PIG_CHECK(lay.speedMsFromDipX(trk.right()) == kSpeedMaxMs, "right edge maps exactly to 2000ms");
        PIG_CHECK(lay.speedMsFromDipX(trk.x - 50.0f) == kSpeedMinMs, "out-of-bounds left clamps to 1ms");
        PIG_CHECK(lay.speedMsFromDipX(trk.right() + 50.0f) == kSpeedMaxMs, "out-of-bounds right clamps to 2000ms");

        // 像素量化误差验收（第二轮 P1-3）：
        // 给定像素级 DIP 步进，反算误差 <= max(1, ceil(1999 / trackWidthDip)) ms 且空间误差 <= 1.0 DIP
        const int maxMsQuantum = std::max(1, static_cast<int>(std::ceil(1999.0 / static_cast<double>(trk.w))));
        int prevMs = 0;
        for (int pxOff = 0; pxOff <= static_cast<int>(std::floor(trk.w)); ++pxOff) {
            const float dipX = trk.x + static_cast<float>(pxOff);
            const int ms = lay.speedMsFromDipX(dipX);
            PIG_CHECK(ms >= prevMs, "slider mapping must be monotonically non-decreasing");
            prevMs = ms;

            const float roundTripX = lay.dipXFromSpeedMs(ms);
            PIG_CHECK(std::abs(roundTripX - dipX) <= 1.0f,
                      "slider DIP round-trip quantization error must be <= 1.0 DIP");
        }

        for (int ms = kSpeedMinMs; ms <= kSpeedMaxMs; ms += 17) {
            const float dipX = lay.dipXFromSpeedMs(ms);
            const float snappedPx = std::round(dipX);
            const int decoded = lay.speedMsFromDipX(snappedPx);
            PIG_CHECK(std::abs(decoded - ms) <= maxMsQuantum,
                      "slider ms round-trip error within single-pixel quantum");
        }
    }

    // DPI 像素 <-> DIP 坐标映射精度校验
    for (float scale : { 1.0f, 1.25f, 1.5f, 2.0f }) {
        for (int px : { 0, 120, 480, 960, 1440, 1920 }) {
            const float dip = UILayout::pxToDip(px, scale);
            const int back  = UILayout::dipToPx(dip, scale);
            PIG_CHECK(std::abs(back - px) <= 1, "px->dip->px round-trip within 1 physical pixel");
        }
    }
}

void testModalHitTestingIsolation() {
    UILayout lay;
    lay.compute(1360.0f, 840.0f, 1.0f, MatchMode::TeamBattle, 10, true, true);

    // 模态打开时，底部按钮不应穿透触发
    const HitZone playBtn = lay.hitTest(40.0f, lay.bottomBar.centerY(), true);
    PIG_CHECK(playBtn.id == HitId::None, "modal open must block clicks to underlying toolbar");

    // 模态关闭按钮可正常命中
    HitZone closeZone{};
    for (const auto& hz : lay.hitZones) {
        if (hz.id == HitId::ModalClose) { closeZone = hz; break; }
    }
    PIG_CHECK(closeZone.id == HitId::ModalClose, "modal close hit zone present");
    const HitZone hit = lay.hitTest(closeZone.rect.centerX(), closeZone.rect.centerY(), true);
    PIG_CHECK(hit.id == HitId::ModalClose, "modal close hit test matches");
}

} // namespace

int main() {
    pig_test::LeakGuard leakGuard;

    testLayoutMatrixAndNonOverlap();
    testSpeedSliderPixelQuantizationAndDpiMapping();
    testModalHitTestingIsolation();

    const bool leakFree = leakGuard.verifyZeroLeaks();
    if (pig_test::failureCount() > 0 || !leakFree) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " UI layout check(s) failed.\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount() << " UI layout & DPI quantization checks passed (0 leaks)\n";
    return 0;
}
