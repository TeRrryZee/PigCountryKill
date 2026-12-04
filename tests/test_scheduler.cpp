#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>

#include "ui/sim_scheduler.h"
#include "tests/test_harness.h"

namespace {

using namespace pig::ui;

TimePoint msTime(int64_t ms) {
    return TimePoint(std::chrono::milliseconds(ms));
}

void testIdleZeroBusyWait() {
    SimScheduler s;
    s.reset(msTime(0));
    s.setRunning(false);
    s.setBettingActive(false);
    s.setHasActiveAnimations(false);
    s.setWindowMinimized(false);

    const auto p1 = s.update(msTime(16));
    PIG_CHECK(p1.isIdle && !p1.shouldRender && p1.simStepsToRun == 0,
              "paused with no animations or betting must be idle (WaitMessage, 0% CPU)");

    // 押注活跃或动画活跃时退出静止态
    s.setBettingActive(true);
    const auto p2 = s.update(msTime(33));
    PIG_CHECK(!p2.isIdle, "betting countdown must keep scheduler active");

    // 最小化且暂停时进入静止态
    s.setBettingActive(false);
    s.setHasActiveAnimations(true);
    s.setWindowMinimized(true);
    const auto p3 = s.update(msTime(50));
    PIG_CHECK(p3.isIdle && !p3.shouldRender, "minimized paused window must be idle");
}

void testVsyncAndSoftware60HzPacing() {
    // 1. 硬件 VSync 模式：不额外建议休眠，避免掉到 30Hz
    SimScheduler hw;
    hw.reset(msTime(0));
    hw.setSoftwareRender(false);
    hw.setRunning(true);
    hw.setSpeedMs(500);
    hw.reportPresentDurationMs(16.2);

    const auto hp = hw.update(msTime(16));
    PIG_CHECK(hw.isVsyncPaced(), "hardware target with ~16ms present stays VSync-paced");
    PIG_CHECK(hp.shouldRender && hp.recommendedSleepMs == 0,
              "VSync-paced loop does not sleep extra ms");

    // 2. 连续 <2ms Present（远程桌面/无 VSync 驱动）自动切换至 60Hz 限流
    for (int i = 0; i < 5; ++i) hw.reportPresentDurationMs(0.4);
    PIG_CHECK(!hw.isVsyncPaced(), "fast presents auto-switch to timer-paced 60Hz");

    // 3. 软件渲染模式严格按 60Hz (~16.67ms) 节拍渲染
    SimScheduler sw;
    sw.reset(msTime(0));
    sw.setSoftwareRender(true);
    sw.setRunning(true);
    sw.setSpeedMs(500);

    int renderCount = 0;
    int sleepHints  = 0;
    for (int t = 1; t <= 1000; ++t) {
        const auto p = sw.update(msTime(t));
        if (p.shouldRender) ++renderCount;
        if (p.recommendedSleepMs > 0) ++sleepHints;
    }
    PIG_CHECK(renderCount >= 56 && renderCount <= 64,
              "software pacing should render ~60 frames/sec, got " + std::to_string(renderCount));
    PIG_CHECK(sleepHints > 800, "non-render ticks should provide MsgWaitForMultipleObjects sleep hint");
}

void testUltraFast1msAndSteadyClockIndependence() {
    // 1ms 极速模拟通过时间片批处理推进，不依赖 SetTimer(1)
    SimScheduler fast;
    fast.reset(msTime(0));
    fast.setSoftwareRender(true);
    fast.setRunning(true);
    fast.setSpeedMs(1);

    int totalSteps = 0;
    for (int f = 1; f <= 60; ++f) {
        const int64_t tMs = static_cast<int64_t>(std::lround(static_cast<double>(f) * (1000.0 / 60.0)));
        const auto p = fast.update(msTime(tMs), 128);
        totalSteps += p.simStepsToRun;
    }
    PIG_CHECK(totalSteps >= 980 && totalSteps <= 1020,
              "1ms speed over 1 second (60 frames) should execute ~1000 steps via batching, got " +
              std::to_string(totalSteps));

    // 开发模式始终申请最大批处理步数
    fast.setDevFastMode(true);
    const auto dp = fast.update(msTime(1017), 256);
    PIG_CHECK(dp.simStepsToRun == 256, "devFastMode requests full maxStepsPerFrame batch");

    // 验证真实 dtSec 累积与帧率解耦（10Hz vs 60Hz 经过 50 秒累计均精确为 50.0s）
    SimScheduler s10, s60;
    s10.reset(msTime(0)); s10.setBettingActive(true);
    s60.reset(msTime(0)); s60.setBettingActive(true);

    double elapsed10 = 0.0, elapsed60 = 0.0;
    for (int i = 1; i <= 500; ++i) elapsed10 += s10.update(msTime(i * 100)).dtSec;
    for (int i = 1; i <= 3000; ++i) elapsed60 += s60.update(msTime(static_cast<int64_t>(std::lround(i * (50000.0 / 3000.0))))).dtSec;

    PIG_CHECK(std::abs(elapsed10 - 50.0) < 0.01 && std::abs(elapsed60 - 50.0) < 0.02,
              "steady_clock dtSec tracks real 50s countdown independent of tick rate");

    // 分位数计算校验
    const std::vector<double> vals = { 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0 };
    PIG_CHECK(std::abs(SimScheduler::computePercentile(vals, 50.0) - 5.5) < 1e-6, "P50 exact");
    PIG_CHECK(std::abs(SimScheduler::computePercentile(vals, 95.0) - 9.55) < 1e-6, "P95 exact");
}

} // namespace

int main() {
    pig_test::LeakGuard leakGuard;

    testIdleZeroBusyWait();
    testVsyncAndSoftware60HzPacing();
    testUltraFast1msAndSteadyClockIndependence();

    const bool leakFree = leakGuard.verifyZeroLeaks();
    if (pig_test::failureCount() > 0 || !leakFree) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " scheduler check(s) failed.\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount() << " scheduler & pacing checks passed (0 leaks)\n";
    return 0;
}
