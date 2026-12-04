#include "ui/sim_scheduler.h"

#include <cmath>

namespace pig::ui {

namespace {
constexpr double kTargetFrameMs = 1000.0 / 60.0; // 16.6667ms (60Hz)
}

SimScheduler::SimScheduler() = default;

void SimScheduler::reset(TimePoint now) {
    initialized_       = true;
    lastTickTime_      = now;
    lastRenderTime_    = now;
    simAccumulatorMs_  = 0.0;
    fastPresentStreak_ = 0;
}

void SimScheduler::setRunning(bool running) {
    running_ = running;
    if (!running_) {
        simAccumulatorMs_ = 0.0;
    }
}

void SimScheduler::setDevFastMode(bool devMode) {
    devFastMode_ = devMode;
}

void SimScheduler::setSpeedMs(int speedMs) {
    speedMs_ = std::clamp(speedMs, 1, 2000);
}

void SimScheduler::setBettingActive(bool active) {
    bettingActive_ = active;
}

void SimScheduler::setHasActiveAnimations(bool active) {
    hasAnimations_ = active;
}

void SimScheduler::setWindowMinimized(bool minimized) {
    minimized_ = minimized;
}

void SimScheduler::setSoftwareRender(bool swRender) {
    softwareRender_ = swRender;
    if (swRender) {
        vsyncDetected_ = false;
    }
}

void SimScheduler::reportPresentDurationMs(double presentMs) {
    if (softwareRender_) {
        vsyncDetected_ = false;
        return;
    }
    // 连续多次 EndDraw 耗时 < 2ms 说明驱动/远程桌面未阻塞 VSync，切至精准 60Hz 定时限流
    if (presentMs < 2.0) {
        ++fastPresentStreak_;
        if (fastPresentStreak_ >= 4) {
            vsyncDetected_ = false;
        }
    } else {
        fastPresentStreak_ = 0;
        vsyncDetected_ = true;
    }
}

void SimScheduler::reportFrameWorkDurationMs(double workMs) {
    if (workMs > 0.01) {
        const double instFps = std::min(240.0, 1000.0 / workMs);
        smoothedFps_ = smoothedFps_ * 0.85 + instFps * 0.15;
    }
}

SchedulerFramePlan SimScheduler::update(TimePoint now, int maxStepsPerFrame) {
    SchedulerFramePlan plan{};
    if (!initialized_) {
        reset(now);
    }

    const double rawDtMs = std::chrono::duration<double, std::milli>(now - lastTickTime_).count();
    lastTickTime_ = now;
    // 防止调试中断/系统休眠造成超大 dt 跳变
    const double dtMs = std::clamp(rawDtMs, 0.0, 250.0);
    plan.dtSec = dtMs / 1000.0;

    // 静止态判定：暂停且无押注倒计时且无活跃动画，或窗口已最小化且未处于极速运行
    const bool activeVisual = running_ || bettingActive_ || hasAnimations_;
    if (minimized_ && !running_) {
        plan.isIdle = true;
        plan.shouldRender = false;
        return plan;
    }
    if (!activeVisual) {
        plan.isIdle = true;
        plan.shouldRender = false;
        simAccumulatorMs_ = 0.0;
        return plan;
    }

    plan.isIdle = false;

    // 计算本周期应当执行的模拟步数（1ms 极速或开发模式使用批处理时间片，不依赖 SetTimer）
    if (running_) {
        if (devFastMode_) {
            plan.simStepsToRun = std::max(1, maxStepsPerFrame);
        } else {
            simAccumulatorMs_ += dtMs;
            const double stepInterval = static_cast<double>(std::max(1, speedMs_));
            const int dueSteps = static_cast<int>(std::floor(simAccumulatorMs_ / stepInterval));
            if (dueSteps > 0) {
                plan.simStepsToRun = std::min(dueSteps, std::max(1, maxStepsPerFrame));
                simAccumulatorMs_ -= static_cast<double>(plan.simStepsToRun) * stepInterval;
                // 若积压过多，保留最多 2 步余量避免雪崩
                const double capMs = stepInterval * 2.0;
                if (simAccumulatorMs_ > capMs) simAccumulatorMs_ = capMs;
            }
        }
    }

    // 帧节拍协调：硬件 VSync 主导时不额外睡满 16ms 避免掉帧至 30Hz；软件/无 VSync 时按 60Hz 限流
    const double sinceRenderMs = std::chrono::duration<double, std::milli>(now - lastRenderTime_).count();
    if (minimized_) {
        plan.shouldRender = false;
        plan.recommendedSleepMs = 16;
    } else if (isVsyncPaced()) {
        plan.shouldRender = true;
        lastRenderTime_ = now;
        plan.recommendedSleepMs = 0; // 由 Direct2D EndDraw() VSync 自然节流
    } else {
        if (sinceRenderMs >= kTargetFrameMs - 0.5) {
            plan.shouldRender = true;
            lastRenderTime_ = now;
            plan.recommendedSleepMs = 0;
        } else {
            plan.shouldRender = false;
            const double rem = std::max(1.0, kTargetFrameMs - sinceRenderMs);
            plan.recommendedSleepMs = static_cast<uint32_t>(std::floor(rem));
        }
    }

    return plan;
}

void SimScheduler::clampAccumulatorAfterBatch(int stepsExecuted, bool hitWallBudget) {
    (void)stepsExecuted;
    if (hitWallBudget) {
        simAccumulatorMs_ = 0.0;
    }
}

double SimScheduler::computePercentile(std::vector<double> values, double pct) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const double clamped = std::clamp(pct, 0.0, 100.0);
    const double idx = (clamped / 100.0) * static_cast<double>(values.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(idx));
    const size_t hi = std::min(values.size() - 1, lo + 1);
    const double frac = idx - static_cast<double>(lo);
    return values[lo] * (1.0 - frac) + values[hi] * frac;
}

} // namespace pig::ui
