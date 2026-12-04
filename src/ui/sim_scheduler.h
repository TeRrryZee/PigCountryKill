#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <vector>

namespace pig::ui {

using SteadyClock = std::chrono::steady_clock;
using TimePoint   = SteadyClock::time_point;

struct SchedulerFramePlan {
    int    simStepsToRun   = 0;     // 本帧应推进的核心模拟步数（含 1ms/极速批处理）
    double dtSec           = 0.0;   // 本帧真实经过秒数（驱动动画与 50s 押注倒计时）
    bool   shouldRender    = false; // 是否应触发本帧绘制
    bool   isIdle          = true;  // 静止态：主循环应调用 WaitMessage() 零空转
    uint32_t recommendedSleepMs = 0; // 活跃无 VSync 时 MsgWaitForMultipleObjects 建议休眠毫秒
};

// 独立于 WM_TIMER 与 HWND 的高精度调度器（steady_clock + 时间片批处理 + 静止零空转 + VSync 协调）
class SimScheduler {
public:
    SimScheduler();

    void reset(TimePoint now = SteadyClock::now());

    // 状态输入
    void setRunning(bool running);
    void setDevFastMode(bool devMode);
    void setSpeedMs(int speedMs);
    void setBettingActive(bool active);
    void setHasActiveAnimations(bool active);
    void setWindowMinimized(bool minimized);
    void setSoftwareRender(bool swRender);

    // 由渲染层在 EndDraw() 结束后汇报呈现耗时，自动探测 VSync 是否主导 60Hz
    void reportPresentDurationMs(double presentMs);
    void reportFrameWorkDurationMs(double workMs);

    // 推进 1 个调度周期：仅依赖真实时间 now，绝不依赖 WM_TIMER 计数
    SchedulerFramePlan update(TimePoint now, int maxStepsPerFrame = 256);

    // 通知外部刚刚执行了时间片批处理（当单帧批处理耗时超预算时，重置剩余积压避免卡死 UI）
    void clampAccumulatorAfterBatch(int stepsExecuted, bool hitWallBudget);

    // 查询
    bool   isRunning()      const { return running_; }
    bool   isDevFastMode()  const { return devFastMode_; }
    int    speedMs()        const { return speedMs_; }
    bool   isVsyncPaced()   const { return !softwareRender_ && vsyncDetected_; }
    double smoothedFps()    const { return smoothedFps_; }

    // 诊断统计（用于 --perf-probe 统计 P50/P95/P99）
    static double computePercentile(std::vector<double> values, double pct);

private:
    bool      initialized_     = false;
    TimePoint lastTickTime_{};
    TimePoint lastRenderTime_{};

    bool   running_            = false;
    bool   devFastMode_        = false;
    int    speedMs_            = 600;
    bool   bettingActive_      = false;
    bool   hasAnimations_      = false;
    bool   minimized_          = false;
    bool   softwareRender_     = false;
    bool   vsyncDetected_      = true;

    double simAccumulatorMs_   = 0.0;
    double smoothedFps_        = 60.0;
    int    fastPresentStreak_  = 0;
};

} // namespace pig::ui
