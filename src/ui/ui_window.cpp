#include "ui/ui_window.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

#include <dwmapi.h>
#include <windowsx.h>

#include "core/logger.h"
#include "core/versions.h"

namespace pig::ui {

namespace {

constexpr wchar_t kWindowClassName[] = L"PigCountryKillV2D2DWindow";

std::wstring utf8ToWideWin(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

using GetDpiForWindowFn = UINT(WINAPI*)(HWND);

} // namespace

AppWindow::AppWindow() = default;

AppWindow::~AppWindow() {
    state_.teamSession.abortAndRefundIfLocked(state_.wallet, RefundReason::ModeSwitchOrReset);
    state_.wallet.close();
    renderer_.shutdown();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

float AppWindow::queryWindowDpi() const {
    if (hwnd_) {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        if (u32) {
            const auto raw = reinterpret_cast<void*>(GetProcAddress(u32, "GetDpiForWindow"));
            auto fn = reinterpret_cast<GetDpiForWindowFn>(raw);
            if (fn) {
                const UINT d = fn(hwnd_);
                if (d >= 72) return static_cast<float>(d);
            }
        }
    }
    HDC hdc = GetDC(hwnd_);
    const int dpiX = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
    if (hdc) ReleaseDC(hwnd_, hdc);
    return (dpiX >= 72) ? static_cast<float>(dpiX) : 96.0f;
}

void AppWindow::enableDarkTitleBar() {
    if (!hwnd_) return;
    const BOOL dark = TRUE;
    // Win11 (20) 与早期 Win10 (19) 均尝试启用沉浸式深色标题栏
    DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd_, 19, &dark, sizeof(dark));
}

bool AppWindow::create(HINSTANCE hInst, int nCmdShow, const AppLaunchOptions& opts) {
    hInst_ = hInst;
    state_.softwareRender = opts.softwareRender;
    perfOutPath_          = opts.perfOutPath;
    state_.dataDir        = opts.dataDir.empty() ? WalletJournal::defaultDataDir() : opts.dataDir;
    state_.scheduler.setSoftwareRender(opts.softwareRender);

    if (!opts.assetsDir.empty()) {
        renderer_.assets().setExternalRoot(opts.assetsDir);
    }

    // 打开 WAL 账本与版本化统计（自动备份迁移旧版 pigcoins.dat / stats.dat）
    const JournalOpenReport walRep = state_.wallet.open(state_.dataDir);
    if (walRep.status == JournalOpenStatus::CorruptMiddleFrame) {
        state_.walWarningBanner =
            "警告：检测到钱包账本中间帧损坏！已备份至 " + walRep.corruptBackupPath +
            " 并锁定写入以防吞账。";
    } else if (walRep.autoRefundedCount > 0) {
        showToast("已从异常退出中自动退还 " + std::to_string(walRep.autoRefundedCount) + " 笔托管押注本金", 4.0);
    } else if (walRep.status == JournalOpenStatus::MigratedLegacy) {
        showToast("已无损迁移旧版猪猪币余额：" + std::to_string(walRep.migratedLegacyCoins) + " 币", 3.5);
    }

    state_.stats.load(state_.dataDir);

    if (!renderer_.initializeFactories()) {
        return false;
    }

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = wndProcThunk;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&wc);

    const std::wstring title = utf8ToWideWin(std::string("猪国杀 ") + APP_VERSION + " — 国风墨金对战模拟器");
    const int initW = 1360;
    const int initH = 840;

    hwnd_ = CreateWindowExW(
        0, kWindowClassName, title.c_str(),
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, initW, initH,
        nullptr, nullptr, hInst, this);
    if (!hwnd_) return false;

    enableDarkTitleBar();
    dpi_ = queryWindowDpi();

    // 根据实际屏幕 DPI 缩放初始窗口，确保 1.0x–2.0x 下初始视觉尺寸一致
    if (std::abs(dpi_ - 96.0f) > 1.0f) {
        const float scale = dpi_ / 96.0f;
        SetWindowPos(hwnd_, nullptr, 0, 0,
                     static_cast<int>(std::lround(initW * scale)),
                     static_cast<int>(std::lround(initH * scale)),
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    renderer_.ensureHwndTarget(hwnd_,
                               static_cast<uint32_t>(std::max<LONG>(1, rc.right - rc.left)),
                               static_cast<uint32_t>(std::max<LONG>(1, rc.bottom - rc.top)),
                               dpi_, state_.softwareRender);
    state_.isHardwareActive = renderer_.isHardwareActive();
    state_.scheduler.setSoftwareRender(!state_.isHardwareActive);

    startNewClassicMatch(false);
    recomputeLayout();

    if (!opts.perfProbe && !opts.verifyAssets && opts.screenshotDir.empty()) {
        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);
    } else {
        // 探针/截图/资源校验模式仍创建真实窗口但不抢夺前台焦点
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd_);
    }

    state_.scheduler.reset(SteadyClock::now());
    needsRedraw_ = true;
    return true;
}

void AppWindow::recomputeLayout() {
    if (!hwnd_) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const float scale = dpi_ / 96.0f;
    const float wDip = UILayout::pxToDip(rc.right - rc.left, scale);
    const float hDip = UILayout::pxToDip(rc.bottom - rc.top, scale);
    const int pc = (state_.mode == MatchMode::TeamBattle) ? 10 : state_.classicPlayerCount;
    const bool showBet = (state_.mode == MatchMode::TeamBattle && state_.bettingPhase);
    const bool showMod = (state_.activeModal != ActiveModal::None);
    state_.layout.compute(wDip, hDip, scale, state_.mode, pc, showBet, showMod);
}

void AppWindow::refreshSnapshot() {
    if (state_.mode == MatchMode::TeamBattle) {
        state_.snapshot = state_.teamSession.buildSnapshot();
    } else {
        state_.snapshot = state_.classicEngine.buildSnapshot();
    }
}

void AppWindow::appendLogLine(EventType type, const std::string& text, bool highlight) {
    if (text.empty()) return;
    state_.logLines.push_back({ type, text, highlight });
    if (state_.logLines.size() > 800) {
        state_.logLines.erase(state_.logLines.begin(), state_.logLines.begin() + 150);
    }
    if (state_.autoFollowLog) {
        state_.logScrollDip = 1e9f;
    }
}

void AppWindow::showToast(const std::string& text, double durationSec) {
    state_.toastText   = text;
    state_.toastAgeSec = durationSec;
    needsRedraw_       = true;
}

void AppWindow::startNewClassicMatch(bool resetSeed) {
    state_.teamSession.abortAndRefundIfLocked(state_.wallet, RefundReason::ModeSwitchOrReset);
    if (resetSeed) state_.nextSeed += 137ULL;

    state_.mode         = MatchMode::Classic;
    state_.bettingPhase = false;
    state_.teamFinalized = false;
    state_.activeModal  = ActiveModal::None;
    state_.pinnedPlayer = 0;
    state_.arcs.clear();
    state_.popups.clear();
    state_.centerCards.clear();
    state_.danmaku.clear();
    state_.danmakuQueue.clear();
    state_.logLines.clear();
    state_.autoFollowLog = true;

    SearchBudget budget{};
    budget.deterministicMode = false;
    budget.maxMs = 15;
    state_.classicEngine.clearPlayerPolicies();
    state_.classicEngine.setDefaultPolicy(createAIPolicy(state_.aiKind, budget));

    MatchConfig cfg{};
    cfg.matchId             = state_.nextMatchId++;
    cfg.mode                = MatchMode::Classic;
    cfg.masterSeed          = state_.nextSeed;
    cfg.playerCount         = state_.classicPlayerCount;
    cfg.maxRounds           = 60;
    cfg.maxSteps            = 30000;
    cfg.recordReplay        = true;
    cfg.deterministicSearch = false;
    state_.classicEngine.initMatch(cfg);

    refreshSnapshot();
    appendLogLine(EventType::SystemInfo,
                  "新开经典身份局 (" + std::to_string(state_.classicPlayerCount) +
                  "人 | 种子 " + std::to_string(cfg.masterSeed) + ")", true);
    state_.scheduler.setBettingActive(false);
    recomputeLayout();
    needsRedraw_ = true;
}

void AppWindow::startNewTeamMatch(bool resetSeed) {
    state_.teamSession.abortAndRefundIfLocked(state_.wallet, RefundReason::ModeSwitchOrReset);
    if (resetSeed) state_.nextSeed += 137ULL;

    state_.mode              = MatchMode::TeamBattle;
    state_.bettingPhase      = !state_.devMode;
    state_.bettingElapsedSec = 0.0;
    state_.teamFinalized     = false;
    state_.activeModal       = ActiveModal::None;
    state_.pinnedPlayer      = 0;
    state_.arcs.clear();
    state_.popups.clear();
    state_.centerCards.clear();
    state_.danmaku.clear();
    state_.danmakuQueue.clear();
    state_.logLines.clear();
    state_.autoFollowLog = true;
    state_.scheduler.setRunning(state_.devMode);

    const uint64_t mid = state_.nextMatchId++;
    state_.teamSession.prepareMatch(mid, state_.nextSeed, state_.aiKind, nullptr, false, true);
    if (state_.devMode) {
        state_.teamSession.finishBettingEarly();
    }

    refreshSnapshot();
    appendLogLine(EventType::SystemInfo,
                  "斗猪猪 5v5 开盘！50秒押注阶段开启 (局号 #" + std::to_string(mid) + ")", true);
    state_.scheduler.setBettingActive(state_.bettingPhase);
    recomputeLayout();
    needsRedraw_ = true;
}

void AppWindow::switchMode(MatchMode newMode) {
    if (newMode == state_.mode) return;
    state_.scheduler.setRunning(false);
    if (newMode == MatchMode::TeamBattle) {
        startNewTeamMatch(true);
    } else {
        startNewClassicMatch(true);
    }
}

void AppWindow::cycleAiPolicy() {
    if (state_.aiKind == AIPolicyKind::Smart) state_.aiKind = AIPolicyKind::Heuristic;
    else if (state_.aiKind == AIPolicyKind::Heuristic) state_.aiKind = AIPolicyKind::Random;
    else state_.aiKind = AIPolicyKind::Smart;

    if (state_.mode == MatchMode::TeamBattle) startNewTeamMatch(true);
    else startNewClassicMatch(true);
    showToast("已切换 AI 策略并重开对局", 2.0);
}

void AppWindow::ingestEvents(const std::vector<GameEvent>& events, const std::vector<std::string>* commentaryLines) {
    if (commentaryLines && !commentaryLines->empty()) {
        for (const auto& c : *commentaryLines) {
            appendLogLine(EventType::SkillTrigger, c, false);
        }
    }

    for (const auto& ev : events) {
        if (!commentaryLines && !ev.text.empty() && ev.type != EventType::Draw) {
            appendLogLine(ev.type, ev.text, ev.type == EventType::MatchEnd || ev.type == EventType::Die);
        }

        if (state_.devMode) continue;

        if (ev.hasArrow() && ev.actor.has_value() && ev.target.has_value() && *ev.actor != *ev.target) {
            FlyArcAnim arc{};
            arc.from = *ev.actor;
            arc.to   = *ev.target;
            arc.cardId = ev.cardId;
            arc.type   = ev.type;
            arc.isFriendlySplash = ev.isFriendlySplash;
            state_.arcs.push_back(arc);
            if (state_.arcs.size() > 18) state_.arcs.erase(state_.arcs.begin());
        }

        if (ev.cardId < DECK_SIZE && ev.type != EventType::Draw && ev.type != EventType::Discard) {
            CenterCardAnim cc{};
            cc.cardId = ev.cardId;
            if (ev.actor.has_value()) {
                cc.caption = "#" + std::to_string(*ev.actor) + " 打出";
            }
            state_.centerCards.push_back(cc);
            if (state_.centerCards.size() > 6) state_.centerCards.erase(state_.centerCards.begin());
        }

        if ((ev.type == EventType::Damage || ev.type == EventType::LoseHp) && ev.target.has_value()) {
            state_.popups.push_back({ *ev.target, "-" + std::to_string(std::max(1, ev.amount)), false, false, 0.0, 1.1 });
        } else if (ev.type == EventType::Heal && ev.target.has_value()) {
            state_.popups.push_back({ *ev.target, "+" + std::to_string(std::max(1, ev.amount)), true, false, 0.0, 1.1 });
        } else if (ev.type == EventType::SkillTrigger && ev.actor.has_value() && !ev.skillTag.empty()) {
            state_.popups.push_back({ *ev.actor, "【" + ev.skillTag + "】", false, true, 0.0, 1.0 });
        }
        if (state_.popups.size() > 16) state_.popups.erase(state_.popups.begin());
    }
}

void AppWindow::executeOneStep() {
    if (state_.mode == MatchMode::TeamBattle) {
        if (state_.bettingPhase) {
            state_.teamSession.finishBettingEarly();
            state_.bettingPhase = false;
            state_.scheduler.setBettingActive(false);
            recomputeLayout();
        }

        if (state_.teamSession.engine().isGameOver()) {
            if (!state_.teamFinalized) {
                state_.lastFinalization = state_.teamSession.finalizeMatch(state_.wallet, state_.stats, state_.dataDir);
                state_.teamFinalized = true;
                appendLogLine(EventType::MatchEnd, state_.lastFinalization.title.mainTitle, true);
                if (!state_.devMode) {
                    state_.scheduler.setRunning(false);
                    state_.activeModal = ActiveModal::Settlement;
                    recomputeLayout();
                } else {
                    state_.devNextMatchPause = 0.25;
                }
            }
            return;
        }

        std::vector<std::string> newComm;
        const CommandResult cr = state_.teamSession.stepBattle(&newComm);
        refreshSnapshot();
        ingestEvents(cr.events, &newComm);

        if (state_.teamSession.engine().isGameOver() && !state_.teamFinalized) {
            state_.lastFinalization = state_.teamSession.finalizeMatch(state_.wallet, state_.stats, state_.dataDir);
            state_.teamFinalized = true;
            appendLogLine(EventType::MatchEnd, state_.lastFinalization.title.mainTitle, true);
            if (!state_.devMode) {
                state_.scheduler.setRunning(false);
                state_.activeModal = ActiveModal::Settlement;
                recomputeLayout();
            } else {
                state_.devNextMatchPause = 0.25;
            }
        }
    } else {
        if (state_.classicEngine.isGameOver()) {
            state_.scheduler.setRunning(false);
            return;
        }
        const CommandResult cr = state_.classicEngine.step();
        refreshSnapshot();
        ingestEvents(cr.events, nullptr);
        if (state_.classicEngine.isGameOver()) {
            state_.scheduler.setRunning(false);
            appendLogLine(EventType::MatchEnd, "战局终结：" + state_.snapshot.resultText, true);
        }
    }
    needsRedraw_ = true;
}

void AppWindow::updateAnimationsAndBetting(double dtSec) {
    if (dtSec <= 0.0) return;

    // 1. 真实 steady_clock 推进 50 秒押注时间轴
    if (state_.mode == MatchMode::TeamBattle && state_.bettingPhase) {
        state_.bettingElapsedSec += dtSec;
        std::vector<DanmakuMsg> newDm;
        std::vector<BetRecord> newBets;
        const bool stillOpen = state_.teamSession.tickBetting(state_.bettingElapsedSec, newDm, newBets);
        for (const auto& dm : newDm) {
            state_.danmakuQueue.push_back(dm);
            appendLogLine(EventType::SystemInfo, "[" + dm.speaker + "] " + dm.text, false);
        }
        if (!stillOpen) {
            state_.bettingPhase = false;
            state_.scheduler.setBettingActive(false);
            state_.scheduler.setRunning(true);
            appendLogLine(EventType::SystemInfo, "封盘锁定！5v5 自动团战正式开始！", true);
            recomputeLayout();
        }
        needsRedraw_ = true;
    }

    // 开发模式连跑局间短暂停顿自动开下一局
    if (state_.devMode && state_.mode == MatchMode::TeamBattle && state_.teamFinalized) {
        state_.devNextMatchPause -= dtSec;
        if (state_.devNextMatchPause <= 0.0) {
            startNewTeamMatch(true);
        }
    }

    // 2. 4 轨道限流弹幕发射与滚动（防止高频刷屏叠字）
    state_.danmakuCooldownSec = std::max(0.0, state_.danmakuCooldownSec - dtSec);
    if (!state_.danmakuQueue.empty() && state_.danmakuCooldownSec <= 0.0 && state_.danmaku.size() < 12) {
        std::array<bool, kDanmakuLaneCount> laneBusy{};
        for (const auto& dm : state_.danmaku) {
            if (dm.xNorm > 0.58f && dm.lane >= 0 && dm.lane < kDanmakuLaneCount) {
                laneBusy[static_cast<size_t>(dm.lane)] = true;
            }
        }
        int freeLane = -1;
        for (int l = 0; l < kDanmakuLaneCount; ++l) {
            if (!laneBusy[static_cast<size_t>(l)]) { freeLane = l; break; }
        }
        if (freeLane >= 0) {
            const DanmakuMsg msg = state_.danmakuQueue.front();
            state_.danmakuQueue.pop_front();
            state_.danmaku.push_back({ freeLane, 1.02f, 0.145f + 0.015f * static_cast<float>(freeLane),
                                       msg.speaker, msg.text, msg.choice });
            state_.danmakuCooldownSec = 0.28;
        }
    }
    for (auto& dm : state_.danmaku) {
        dm.xNorm -= dm.speed * static_cast<float>(dtSec);
    }
    state_.danmaku.erase(
        std::remove_if(state_.danmaku.begin(), state_.danmaku.end(),
                       [](const ActiveDanmaku& d) { return d.xNorm < -0.95f; }),
        state_.danmaku.end());

    // 3. 弧线、飘字、中央出牌焦点与 Toast 老化
    auto ageVec = [dtSec](auto& vec) {
        for (auto& item : vec) item.ageSec += dtSec;
        vec.erase(std::remove_if(vec.begin(), vec.end(),
                                 [](const auto& item) { return item.ageSec >= item.lifeSec; }),
                  vec.end());
    };
    ageVec(state_.arcs);
    ageVec(state_.popups);
    ageVec(state_.centerCards);

    if (state_.toastAgeSec > 0.0) {
        state_.toastAgeSec = std::max(0.0, state_.toastAgeSec - dtSec);
    }

    state_.scheduler.setHasActiveAnimations(state_.hasActiveAnimations());
}

void AppWindow::updateSliderFromDipX(float dipX) {
    const int ms = state_.layout.speedMsFromDipX(dipX);
    state_.scheduler.setSpeedMs(ms);
    if (ms > 1 && state_.devMode) {
        state_.devMode = false;
        state_.scheduler.setDevFastMode(false);
    }
    needsRedraw_ = true;
}

void AppWindow::handleHitClick(const HitZone& hz, float dipX) {
    switch (hz.id) {
        case HitId::TabClassic:
            switchMode(MatchMode::Classic);
            break;
        case HitId::TabTeamBattle:
            switchMode(MatchMode::TeamBattle);
            break;
        case HitId::BtnPlayerCountMinus:
            if (state_.classicPlayerCount > 5) {
                --state_.classicPlayerCount;
                startNewClassicMatch(true);
            }
            break;
        case HitId::BtnPlayerCountPlus:
            if (state_.classicPlayerCount < 10) {
                ++state_.classicPlayerCount;
                startNewClassicMatch(true);
            }
            break;
        case HitId::BtnAiPolicyCycle:
            cycleAiPolicy();
            break;
        case HitId::BtnClaimRelief:
            if (state_.wallet.canClaimRelief()) {
                const TxStatus st = state_.wallet.claimRelief(state_.wallet.allocateTxId());
                if (st == TxStatus::Ok) {
                    showToast("破产救济豆 +2,000 已落盘到账！", 2.8);
                }
            } else {
                showToast("余额不足 100 且无在途锁单时，每日可领 3 次救济豆", 2.5);
            }
            break;
        case HitId::BtnStatsModal:
            state_.activeModal = (state_.activeModal == ActiveModal::Stats) ? ActiveModal::None : ActiveModal::Stats;
            recomputeLayout();
            break;
        case HitId::BtnExportReplay: {
            const ReplayLog& rep = (state_.mode == MatchMode::TeamBattle)
                                       ? state_.teamSession.engine().replayLog()
                                       : state_.classicEngine.replayLog();
            const std::filesystem::path p =
                std::filesystem::u8path(state_.dataDir) /
                ("replay_" + std::to_string(rep.header.matchId) + ".txt");
            std::string err;
            if (rep.saveToFile(p.u8string(), &err)) {
                showToast("回放已导出：" + p.filename().u8string(), 3.0);
            } else {
                showToast("回放导出失败：" + err, 3.0);
            }
            break;
        }
        case HitId::BtnDevMode:
            state_.devMode = !state_.devMode;
            state_.scheduler.setDevFastMode(state_.devMode);
            if (state_.devMode) {
                state_.scheduler.setSpeedMs(1);
                if (state_.mode == MatchMode::TeamBattle && state_.bettingPhase) {
                    state_.teamSession.finishBettingEarly();
                    state_.bettingPhase = false;
                    state_.scheduler.setBettingActive(false);
                    recomputeLayout();
                }
                state_.scheduler.setRunning(true);
                showToast("已开启极速批处理模式 (1ms 时间片)", 2.2);
            } else {
                showToast("已退出极速模式", 1.8);
            }
            break;
        case HitId::BtnPlayPause:
            if (state_.mode == MatchMode::TeamBattle && state_.bettingPhase) {
                state_.teamSession.finishBettingEarly();
                state_.bettingPhase = false;
                state_.scheduler.setBettingActive(false);
                state_.scheduler.setRunning(true);
                recomputeLayout();
            } else {
                state_.scheduler.setRunning(!state_.scheduler.isRunning());
            }
            break;
        case HitId::BtnStep:
            state_.scheduler.setRunning(false);
            executeOneStep();
            break;
        case HitId::BtnReset:
            if (state_.mode == MatchMode::TeamBattle) startNewTeamMatch(true);
            else startNewClassicMatch(true);
            break;
        case HitId::SliderSpeed:
            state_.draggingSpeed = true;
            SetCapture(hwnd_);
            updateSliderFromDipX(dipX);
            break;
        case HitId::BtnReloadAssets:
            renderer_.reloadAssets();
            {
                const AssetSummary s = renderer_.assets().summary();
                showToast("F5 素材热重载完成：外置 " + std::to_string(s.externalCount) +
                          " / 内嵌 " + std::to_string(s.embeddedCount) +
                          " / 矢量 " + std::to_string(s.fallbackCount), 2.8);
            }
            break;
        case HitId::BetSideRed:
            state_.selectedBetSide = BetChoice::Red;
            break;
        case HitId::BetSideBlue:
            state_.selectedBetSide = BetChoice::Blue;
            break;
        case HitId::BetSideDraw:
            state_.selectedBetSide = BetChoice::Draw;
            break;
        case HitId::BetChip100:
        case HitId::BetChip500:
        case HitId::BetChip1000:
            state_.selectedStake = static_cast<int64_t>(hz.param);
            break;
        case HitId::BetChipAllIn: {
            const int32_t oddsT = state_.teamSession.betting().odds().oddsTenthsFor(state_.selectedBetSide);
            const int64_t maxSt = OddsCalculator::maxAllowedStake(state_.wallet.balance(), oddsT);
            state_.selectedStake = (maxSt >= kMinStake) ? maxSt : kMinStake;
            break;
        }
        case HitId::BetBtnConfirm: {
            const PlayerBetOutcome out =
                state_.teamSession.placePlayerBet(state_.wallet, state_.selectedBetSide, state_.selectedStake);
            showToast(out.message, 2.6);
            if (out.status == TxStatus::Ok) {
                appendLogLine(EventType::Equip,
                              std::string("玩家锁定押注：") + betChoiceName(state_.selectedBetSide) + " " +
                              std::to_string(state_.selectedStake) + " 币 @" +
                              std::to_string(out.lockedOddsTenths / 10) + "." +
                              std::to_string(out.lockedOddsTenths % 10) + "x", true);
            }
            break;
        }
        case HitId::BetBtnStartNow:
            state_.teamSession.finishBettingEarly();
            state_.bettingPhase = false;
            state_.scheduler.setBettingActive(false);
            state_.scheduler.setRunning(true);
            recomputeLayout();
            break;
        case HitId::ModalClose:
            state_.activeModal = ActiveModal::None;
            recomputeLayout();
            break;
        case HitId::ModalNextMatch:
            state_.activeModal = ActiveModal::None;
            if (state_.mode == MatchMode::TeamBattle) startNewTeamMatch(true);
            else startNewClassicMatch(true);
            break;
        default:
            if (hz.id >= HitId::PlayerCardBase && hz.param >= 1 && hz.param <= static_cast<int>(kMaxPlayers)) {
                state_.pinnedPlayer = (state_.pinnedPlayer == hz.param) ? 0 : hz.param;
            } else {
                state_.pinnedPlayer = 0;
            }
            break;
    }
    needsRedraw_ = true;
}

LRESULT CALLBACK AppWindow::wndProcThunk(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AppWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<AppWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<AppWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->handleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT AppWindow::handleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            const float scale = dpi_ / 96.0f;
            RECT r = { 0, 0, UILayout::dipToPx(kMinWindowWidthDip, scale),
                             UILayout::dipToPx(kMinWindowHeightDip, scale) };
            AdjustWindowRectEx(&r, static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE)), FALSE, 0);
            mmi->ptMinTrackSize.x = r.right - r.left;
            mmi->ptMinTrackSize.y = r.bottom - r.top;
            return 0;
        }

        case WM_DPICHANGED: {
            dpi_ = static_cast<float>(HIWORD(wp));
            const auto* suggested = reinterpret_cast<const RECT*>(lp);
            if (suggested) {
                SetWindowPos(hwnd_, nullptr,
                             suggested->left, suggested->top,
                             suggested->right - suggested->left,
                             suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            RECT rc{};
            GetClientRect(hwnd_, &rc);
            renderer_.resize(static_cast<uint32_t>(std::max<LONG>(1, rc.right - rc.left)),
                             static_cast<uint32_t>(std::max<LONG>(1, rc.bottom - rc.top)),
                             dpi_);
            recomputeLayout();
            needsRedraw_ = true;
            return 0;
        }

        case WM_SIZE: {
            const bool minimized = (wp == SIZE_MINIMIZED);
            state_.scheduler.setWindowMinimized(minimized);
            if (!minimized) {
                const uint32_t pxW = std::max<uint32_t>(1, LOWORD(lp));
                const uint32_t pxH = std::max<uint32_t>(1, HIWORD(lp));
                renderer_.resize(pxW, pxH, dpi_);
                recomputeLayout();
                needsRedraw_ = true;
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            const float scale = dpi_ / 96.0f;
            const float dipX = UILayout::pxToDip(GET_X_LPARAM(lp), scale);
            const float dipY = UILayout::pxToDip(GET_Y_LPARAM(lp), scale);

            if (state_.draggingSpeed) {
                updateSliderFromDipX(dipX);
                return 0;
            }

            const HitZone hz = state_.layout.hitTest(dipX, dipY, state_.activeModal != ActiveModal::None);
            const HitId prevHit = state_.hoveredHit;
            const int prevHovPlayer = state_.hoverPlayer;
            state_.hoveredHit = hz.id;
            state_.hoverPlayer = (hz.id >= HitId::PlayerCardBase) ? hz.param : 0;

            if (state_.hoveredHit != prevHit || state_.hoverPlayer != prevHovPlayer) {
                needsRedraw_ = true;
            }
            return 0;
        }

        case WM_LBUTTONDOWN: {
            const float scale = dpi_ / 96.0f;
            const float dipX = UILayout::pxToDip(GET_X_LPARAM(lp), scale);
            const float dipY = UILayout::pxToDip(GET_Y_LPARAM(lp), scale);
            const HitZone hz = state_.layout.hitTest(dipX, dipY, state_.activeModal != ActiveModal::None);
            handleHitClick(hz, dipX);
            return 0;
        }

        case WM_LBUTTONUP: {
            if (state_.draggingSpeed) {
                state_.draggingSpeed = false;
                ReleaseCapture();
                needsRedraw_ = true;
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            const float rowH = 26.0f;
            const float totalH = static_cast<float>(state_.logLines.size()) * rowH;
            const float maxScroll = std::max(0.0f, totalH - state_.layout.logViewport.h);
            if (state_.autoFollowLog) {
                state_.logScrollDip = maxScroll;
            }
            state_.logScrollDip = std::clamp(state_.logScrollDip - static_cast<float>(delta) * 0.45f, 0.0f, maxScroll);
            state_.autoFollowLog = (state_.logScrollDip >= maxScroll - 4.0f);
            needsRedraw_ = true;
            return 0;
        }

        case WM_KEYDOWN: {
            switch (wp) {
                case VK_SPACE:
                    handleHitClick({ HitId::BtnPlayPause, {}, 0 }, 0.0f);
                    break;
                case VK_RIGHT:
                    handleHitClick({ HitId::BtnStep, {}, 0 }, 0.0f);
                    break;
                case 'R':
                    handleHitClick({ HitId::BtnReset, {}, 0 }, 0.0f);
                    break;
                case 'T':
                    switchMode(MatchMode::TeamBattle);
                    break;
                case 'C':
                    switchMode(MatchMode::Classic);
                    break;
                case 'D':
                    handleHitClick({ HitId::BtnDevMode, {}, 0 }, 0.0f);
                    break;
                case 'P':
                    handleHitClick({ HitId::BtnStatsModal, {}, 0 }, 0.0f);
                    break;
                case VK_F5:
                    handleHitClick({ HitId::BtnReloadAssets, {}, 0 }, 0.0f);
                    break;
                case VK_ESCAPE:
                    state_.activeModal = ActiveModal::None;
                    state_.pinnedPlayer = 0;
                    recomputeLayout();
                    needsRedraw_ = true;
                    break;
                default:
                    break;
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd_, &ps);
            double presentMs = 0.0;
            renderer_.renderHwnd(hwnd_, state_, &presentMs);
            state_.isHardwareActive = renderer_.isHardwareActive();
            EndPaint(hwnd_, &ps);
            needsRedraw_ = false;
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd_, msg, wp, lp);
    }
}

int AppWindow::runMessageLoop() {
    MSG msg{};
    for (;;) {
        // 先排空全部 Win32 输入与系统消息
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                return static_cast<int>(msg.wParam);
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        const TimePoint frameStart = SteadyClock::now();
        const SchedulerFramePlan plan = state_.scheduler.update(frameStart, state_.devMode ? 384 : 128);

        // 静止态：彻底阻塞于 WaitMessage()，杜绝 PeekMessage 空转（CPU ~0%）
        if (plan.isIdle && !needsRedraw_) {
            WaitMessage();
            state_.scheduler.reset(SteadyClock::now());
            continue;
        }

        updateAnimationsAndBetting(plan.dtSec);

        // 执行本帧模拟步数（1ms 极速/开发模式受 8ms 墙钟预算限制，保证 60Hz 丝滑不卡顿）
        if (plan.simStepsToRun > 0) {
            const auto batchStart = SteadyClock::now();
            int executed = 0;
            bool hitBudget = false;
            for (int i = 0; i < plan.simStepsToRun; ++i) {
                executeOneStep();
                ++executed;
                const double batchMs =
                    std::chrono::duration<double, std::milli>(SteadyClock::now() - batchStart).count();
                if (batchMs >= 8.0) {
                    hitBudget = true;
                    break;
                }
            }
            state_.scheduler.clampAccumulatorAfterBatch(executed, hitBudget);
        }

        if (plan.shouldRender || needsRedraw_) {
            double presentMs = 0.0;
            renderer_.renderHwnd(hwnd_, state_, &presentMs);
            state_.isHardwareActive = renderer_.isHardwareActive();
            state_.scheduler.reportPresentDurationMs(presentMs);
            const double workMs =
                std::chrono::duration<double, std::milli>(SteadyClock::now() - frameStart).count();
            state_.lastFrameMs = workMs;
            state_.scheduler.reportFrameWorkDurationMs(workMs);
            needsRedraw_ = false;
        } else if (plan.recommendedSleepMs > 0) {
            // 软件/无 VSync 活跃态精确限流，同时对任意鼠键消息零延迟唤醒
            MsgWaitForMultipleObjects(0, nullptr, FALSE, plan.recommendedSleepMs, QS_ALLINPUT);
        }
    }
}

int AppWindow::runPerfProbe(int frameCount) {
    // 切换到含丰富元素的 5v5 实战场景进行 300 帧实机渲染耗时压测
    startNewTeamMatch(false);
    state_.teamSession.finishBettingEarly();
    state_.bettingPhase = false;
    recomputeLayout();

    std::vector<double> frameMs;
    frameMs.reserve(static_cast<size_t>(frameCount));

    // 预热 15 帧消除首次着色器/字体缓存冷启动毛刺
    for (int i = 0; i < 15; ++i) {
        executeOneStep();
        updateAnimationsAndBetting(1.0 / 60.0);
        renderer_.renderHwnd(hwnd_, state_, nullptr);
    }

    for (int i = 0; i < frameCount; ++i) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const auto t0 = SteadyClock::now();
        if (i % 3 == 0) {
            if (state_.teamSession.engine().isGameOver()) {
                startNewTeamMatch(true);
                state_.teamSession.finishBettingEarly();
                state_.bettingPhase = false;
                recomputeLayout();
            } else {
                executeOneStep();
            }
        }
        updateAnimationsAndBetting(1.0 / 60.0);
        renderer_.renderHwnd(hwnd_, state_, nullptr);
        const auto t1 = SteadyClock::now();
        frameMs.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }

    const double p50 = SimScheduler::computePercentile(frameMs, 50.0);
    const double p95 = SimScheduler::computePercentile(frameMs, 95.0);
    const double p99 = SimScheduler::computePercentile(frameMs, 99.0);
    const double mx  = *std::max_element(frameMs.begin(), frameMs.end());
    const double budget = state_.isHardwareActive ? 16.6 : 33.3;

    std::ostringstream report;
    report << std::fixed << std::setprecision(3);
    report << "PERF_PROBE | backend=" << (state_.isHardwareActive ? "D2D_HW" : "D2D_SW")
           << " | frames=" << frameCount
           << " | P50=" << p50 << "ms"
           << " | P95=" << p95 << "ms"
           << " | P99=" << p99 << "ms"
           << " | Max=" << mx << "ms"
           << " | budget=" << budget << "ms\n";
    std::cout << report.str() << std::flush;
    if (!perfOutPath_.empty()) {
        std::ofstream out(std::filesystem::u8path(perfOutPath_), std::ios::trunc);
        out << report.str();
    }
    return (p95 <= budget) ? 0 : 1;
}

int AppWindow::runScreenshotSuite(const std::string& outDir) {
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::u8path(outDir);
    std::filesystem::create_directories(dir, ec);
    if (ec) return 1;

    auto capture = [&](const std::string& filename, uint32_t w, uint32_t h) -> bool {
        const float scale = 1.0f;
        const int pc = (state_.mode == MatchMode::TeamBattle) ? 10 : state_.classicPlayerCount;
        state_.layout.compute(static_cast<float>(w), static_cast<float>(h), scale,
                              state_.mode, pc,
                              state_.mode == MatchMode::TeamBattle && state_.bettingPhase,
                              state_.activeModal != ActiveModal::None);
        const std::string full = (dir / filename).u8string();
        const bool ok = renderer_.renderToPng(state_, w, h, 96.0f, full);
        std::cout << (ok ? "SCREENSHOT OK: " : "SCREENSHOT FAIL: ") << full << "\n";
        return ok;
    };

    bool allOk = true;

    // 1. 经典 10 人八角战桌（含 脆皮猪/导员猪/早八猪 样板头像 + 出杀焦点 + 攻击弧线）
    state_.classicPlayerCount = 10;
    state_.nextSeed = 20260518ULL;
    startNewClassicMatch(false);
    for (int i = 0; i < 38 && !state_.classicEngine.isGameOver(); ++i) {
        executeOneStep();
        updateAnimationsAndBetting(0.06);
    }
    // 补充一帧视觉焦点展示真实【杀】card_kill.png 与攻击弧线
    CardId killId = 0;
    for (CardId c = 0; c < DECK_SIZE; ++c) {
        if (cardType(c) == 'K') { killId = c; break; }
    }
    state_.centerCards.clear();
    state_.centerCards.push_back({ killId, "#1 发动【杀】", 0.15, 1.35 });
    state_.arcs.push_back({ 1, 4, 0, EventType::PlayKill, 0.25, 1.15, false });
    state_.popups.push_back({ 4, "-1", false, false, 0.20, 1.10 });
    allOk = capture("01_classic_10p.png", 1360, 840) && allOk;

    // 2. 5v5 斗猪猪押注大厅 + 实时 50 秒倒计时 + 4 轨道弹幕 + 动态赔率拔河条
    state_.nextSeed = 20260608ULL;
    startNewTeamMatch(false);
    // 推进至 18 秒触发多位 AI 赌徒发言弹幕并锁一笔玩家下注
    for (int s = 0; s < 36; ++s) {
        updateAnimationsAndBetting(0.5);
    }
    state_.selectedBetSide = BetChoice::Red;
    state_.selectedStake   = 1000;
    (void)state_.teamSession.placePlayerBet(state_.wallet, BetChoice::Red, 1000);
    allOk = capture("02_team5v5_betting_danmaku.png", 1360, 840) && allOk;

    // 3. 5v5 实战 + 钉选角色技能详情浮窗（含完整双技能换行说明 + card_peach.png 焦点）
    state_.teamSession.finishBettingEarly();
    state_.bettingPhase = false;
    state_.scheduler.setBettingActive(false);
    for (int i = 0; i < 24 && !state_.teamSession.engine().isGameOver(); ++i) {
        executeOneStep();
        updateAnimationsAndBetting(0.05);
    }
    // 优先钉选场上拥有样板头像的角色（导员猪/脆皮猪/早八猪）
    int pickInspect = 1;
    for (const auto& pv : state_.snapshot.players) {
        if (pv.pub.character == CHAR_DAOYUAN || pv.pub.character == CHAR_CUIPI || pv.pub.character == CHAR_ZAOBA) {
            pickInspect = pv.pub.id;
            break;
        }
    }
    state_.pinnedPlayer = pickInspect;
    // 找到一张桃 (type=='P') 展示 card_peach.png 样板插画
    CardId peachId = 45;
    for (CardId c = 0; c < DECK_SIZE; ++c) {
        if (cardType(c) == 'P') { peachId = c; break; }
    }
    state_.centerCards.clear();
    state_.centerCards.push_back({ peachId, "回复体力 +1", 0.10, 1.35 });
    allOk = capture("03_skill_inspector.png", 1360, 840) && allOk;

    // 4. 最小窗口 960x640 极端紧凑布局验证（10 人经典模式无重叠）
    state_.pinnedPlayer = 0;
    state_.classicPlayerCount = 10;
    startNewClassicMatch(false);
    for (int i = 0; i < 15 && !state_.classicEngine.isGameOver(); ++i) {
        executeOneStep();
    }
    allOk = capture("04_min_window_960x640.png", 960, 640) && allOk;

    // 5. 5v5 结算弹窗（含多位 AI 赌徒 + 玩家 WAL 派彩明细 + 趣味标题 + MVP）与战绩统计弹窗
    startNewTeamMatch(true);
    for (int s = 0; s < 50; ++s) {
        updateAnimationsAndBetting(0.5);
    }
    state_.selectedBetSide = BetChoice::Red;
    state_.selectedStake   = 500;
    (void)state_.teamSession.placePlayerBet(state_.wallet, BetChoice::Red, 500);
    state_.teamSession.finishBettingEarly();
    state_.bettingPhase = false;
    while (!state_.teamSession.engine().isGameOver()) {
        executeOneStep();
    }
    state_.activeModal = ActiveModal::Settlement;
    allOk = capture("05_settlement_modal.png", 1360, 840) && allOk;

    state_.activeModal = ActiveModal::Stats;
    allOk = capture("06_stats_modal.png", 1360, 840) && allOk;

    return allOk ? 0 : 1;
}

int AppWindow::runVerifyAssets() {
    const AssetSummary s1 = renderer_.assets().summary();
    // 同步测试 F5 热重载路径不会崩溃或泄漏设备位图
    renderer_.reloadAssets();
    const AssetSummary s2 = renderer_.assets().summary();

    std::cout << "VERIFY_ASSETS | total=" << s2.totalSlots
              << " external=" << s2.externalCount
              << " embedded=" << s2.embeddedCount
              << " fallback=" << s2.fallbackCount
              << " | reloadMatch=" << ((s1.totalSlots == s2.totalSlots &&
                                        s1.externalCount == s2.externalCount &&
                                        s1.embeddedCount == s2.embeddedCount) ? "YES" : "NO")
              << "\n" << std::flush;
    return (s2.totalSlots == 27 && s2.fallbackCount == 0 &&
            s1.externalCount == s2.externalCount && s1.embeddedCount == s2.embeddedCount) ? 0 : 1;
}

} // namespace pig::ui
