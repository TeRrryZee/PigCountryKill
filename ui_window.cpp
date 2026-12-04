// ====================================================================
//  ui_window.cpp — 窗口过程、游戏步骤、工具栏管理
// ====================================================================
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <algorithm>

#include "app_state.h"
#include "ui_render.h"
#include "debug_log.h"

#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

// ==================== 游戏步骤 ====================
static void doStep(HWND hwnd) {
    if (g_app->mode == MODE_TEAM_BATTLE) {
        static int tbStepCount = 0; tbStepCount++;
        if (tbStepCount % 100 == 0) {
            char buf[64]; snprintf(buf, sizeof(buf), "doStep team step=%d round=%d", tbStepCount, g_app->teamBattle.roundNumber());
            DBG(buf);
        }
        if (g_app->teamBattle.isGameOver()) {
            if (!g_app->devMode && g_app->running) {
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
            }
            if (g_app->devMode) {
                if (!g_app->battleSettled) {
                    PigCharacter red[5], blue[5];
                    for (int i = 0; i < 5; i++) {
                        red[i] = g_app->teamBattle.player(i + 1).character;
                        blue[i] = g_app->teamBattle.player(i + 6).character;
                    }
                    Player playerData[10];
                    for (int i = 0; i < 10; i++) {
                        playerData[i] = g_app->teamBattle.player(i + 1);
                    }
                    const auto& log = g_app->teamBattle.recentLog();
                    g_app->battleTitle = SettlementManager().generateTitle(
                        g_app->teamBattle.winner(), red, blue,
                        g_app->teamBattle.roundNumber(), log);
                    SettlementManager::updateStats(g_app->charWins, g_app->charGames,
                        g_app->charSurvive, g_app->charKills, g_app->charDamage,
                        g_app->charRounds, g_app->charCards,
                        g_app->redWins, g_app->blueWins, g_app->totalGames,
                        g_app->teamBattle.winner(), red, blue, playerData);
                    SettlementManager::saveStats(g_app->charWins, g_app->charGames,
                        g_app->charSurvive, g_app->charKills, g_app->charDamage,
                        g_app->charRounds, g_app->charCards,
                        g_app->redWins, g_app->blueWins, g_app->totalGames);
                    SettlementManager::saveBalance(g_app->playerCoins);
                    g_app->battleSettled = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    // 已结算，自动重置开下一局
                    g_app->battleSettled = false;
                    CharacterPicker picker;
                    PigCharacter rr[5], bb[5];
                    picker.pick(rr, bb);
                    g_app->odds = picker.odds();
                    PigCharacter cc[10];
                    for (int i = 0; i < 5; i++) { cc[i] = rr[i]; cc[i+5] = bb[i]; }
                    g_app->teamBattle.initBattle(cc);
                    RECT rc3; GetClientRect(hwnd, &rc3);
                    recalcLayout(rc3.right, rc3.bottom);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return;
        }
        ActionInfo ai = g_app->teamBattle.step();
        g_app->lastAction = ai;
        g_app->lastActionTime = nowMs();
        // 开发模式跳过动画
        if (!g_app->devMode) {
        if (ai.hasArrow() && ai.to > 0 && ai.to != ai.from) {
            FlyArrow fa;
            fa.from = ai.from; fa.to = ai.to; fa.card = ai.card;
            fa.birth = g_app->lastActionTime; fa.lifeMs = 1500;
            g_app->arrows.push_back(fa);
            while ((int)g_app->arrows.size() > 20) g_app->arrows.erase(g_app->arrows.begin());
        }
        if (ai.card && ai.type != ActionInfo::DRAW) {
            CenterCard cc;
            cc.card = ai.card; cc.birth = g_app->lastActionTime; cc.lifeMs = 1400;
            g_app->cards.push_back(cc);
            while ((int)g_app->cards.size() > 10) g_app->cards.erase(g_app->cards.begin());
        }
        } // 开发模式跳过动画
        InvalidateRect(hwnd, nullptr, FALSE);
        if (g_app->teamBattle.isGameOver() && !g_app->battleSettled) {
            g_app->running = false;
            KillTimer(hwnd, TIMER_ID);
            g_app->battleSettled = true;
            // 生成战报标题
            PigCharacter red[5], blue[5];
            for (int i = 0; i < 5; i++) {
                red[i] = g_app->teamBattle.player(i + 1).character;
                blue[i] = g_app->teamBattle.player(i + 6).character;
            }
            Player playerData[10];
            for (int i = 0; i < 10; i++) {
                playerData[i] = g_app->teamBattle.player(i + 1);
            }
            const auto& log = g_app->teamBattle.recentLog();
            g_app->battleTitle = SettlementManager().generateTitle(
                g_app->teamBattle.winner(), red, blue,
                g_app->teamBattle.roundNumber(), log);
            // 更新胜率统计
            SettlementManager::updateStats(g_app->charWins, g_app->charGames,
                g_app->charSurvive, g_app->charKills, g_app->charDamage,
                g_app->charRounds, g_app->charCards,
                g_app->redWins, g_app->blueWins, g_app->totalGames,
                g_app->teamBattle.winner(), red, blue, playerData);
            SettlementManager::saveStats(g_app->charWins, g_app->charGames,
                g_app->charSurvive, g_app->charKills, g_app->charDamage,
                g_app->charRounds, g_app->charCards,
                g_app->redWins, g_app->blueWins, g_app->totalGames);
            SettlementManager::saveBalance(g_app->playerCoins);
            // 开发模式：自动重置开下一局并继续运行
            if (g_app->devMode) {
                g_app->battleSettled = false;
                CharacterPicker picker;
                PigCharacter rr[5], bb[5];
                picker.pick(rr, bb);
                g_app->odds = picker.odds();
                PigCharacter cc[10];
                for (int i = 0; i < 5; i++) { cc[i] = rr[i]; cc[i+5] = bb[i]; }
                g_app->teamBattle.initBattle(cc);
                RECT rc3; GetClientRect(hwnd, &rc3);
                recalcLayout(rc3.right, rc3.bottom);
                // 自动继续运行
                if (!g_app->running) {
                    g_app->running = true;
                    SetTimer(hwnd, TIMER_ID, g_app->speedMs, nullptr);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return;
    }

    if (g_app->engine.isGameOver()) {
        if (g_app->running) {
            g_app->running = false;
            KillTimer(hwnd, TIMER_ID);
        }
        return;
    }

    ActionInfo ai = g_app->engine.step();
    g_app->lastAction = ai;
    g_app->lastActionTime = nowMs();

    if (ai.hasArrow() && ai.to > 0 && ai.to != ai.from) {
        FlyArrow fa;
        fa.from = ai.from; fa.to = ai.to; fa.card = ai.card;
        fa.birth = g_app->lastActionTime; fa.lifeMs = 1500;
        g_app->arrows.push_back(fa);
        while ((int)g_app->arrows.size() > 20) g_app->arrows.erase(g_app->arrows.begin());
    }

    if (ai.card && ai.type != ActionInfo::DRAW) {
        CenterCard cc;
        cc.card = ai.card; cc.birth = g_app->lastActionTime; cc.lifeMs = 1400;
        g_app->cards.push_back(cc);
        while ((int)g_app->cards.size() > 10) g_app->cards.erase(g_app->cards.begin());
    }

    InvalidateRect(hwnd, nullptr, FALSE);

    if (g_app->engine.isGameOver()) {
        if (g_app->running) {
            g_app->running = false;
            KillTimer(hwnd, TIMER_ID);
        }
    }
}

// ==================== 主窗口过程 ====================
LRESULT CALLBACK mainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        g_app = (AppState*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)g_app);

        GdiplusStartupInput gdiSI;
        GdiplusStartup(&g_app->gdiToken, &gdiSI, nullptr);

        g_app->engine.initRandom();

        g_app->toolbarH = 44;
        SetTimer(hwnd, ANIM_TIMER, 1000 / ANIM_FPS, nullptr);
        return 0;
    }

    case WM_SIZE: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        RECT rc; GetClientRect(hwnd, &rc);
        g_app->toolbarH = (int)(rc.bottom * 0.058);
        if (g_app->toolbarH < 36) g_app->toolbarH = 36;
        if (g_app->toolbarH > 54) g_app->toolbarH = 54;
        recalcLayout(rc.right, rc.bottom);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_COMMAND: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        WORD id = LOWORD(wp);
        if (id == ID_BTN_PLAY) {
            // 开发模式+团战：一口气跑完→100ms展示→自动下一局
            if (g_app->devMode && g_app->mode == MODE_TEAM_BATTLE) {
                g_app->running = true;
                if (g_app->teamBattle.isGameOver() && g_app->battleSettled) {
                    g_app->battleSettled = false;
                    CharacterPicker picker;
                    PigCharacter rr[5], bb[5];
                    picker.pick(rr, bb);
                    g_app->odds = picker.odds();
                    PigCharacter cc[10];
                    for (int i = 0; i < 5; i++) { cc[i] = rr[i]; cc[i+5] = bb[i]; }
                    g_app->teamBattle.initBattle(cc);
                    RECT rc3; GetClientRect(hwnd, &rc3);
                    recalcLayout(rc3.right, rc3.bottom);
                }
                KillTimer(hwnd, TIMER_ID);
                SetTimer(hwnd, TIMER_ID, 200, nullptr);
            } else if (g_app->engine.isGameOver()) {
                return 0;
            } else if (g_app->running) {
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
            } else {
                g_app->running = true;
                SetTimer(hwnd, TIMER_ID, g_app->speedMs, nullptr);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if (id == ID_BTN_STEP) {
            if (g_app->running) {
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
            }
            doStep(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if (id == ID_BTN_RESET) {
            if (g_app->running) {
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
            }
            g_app->arrows.clear(); g_app->cards.clear();
            if (g_app->mode == MODE_TEAM_BATTLE) {
                g_app->battleSettled = false;
                CharacterPicker picker;
                PigCharacter red[5], blue[5];
                picker.pick(red, blue);
                g_app->odds = picker.odds();
                PigCharacter chars[10];
                for (int i = 0; i < 5; i++) { chars[i] = red[i]; chars[i+5] = blue[i]; }
                g_app->teamBattle.initBattle(chars);
            } else {
                g_app->engine.initRandom();
            }
            RECT rc; GetClientRect(hwnd, &rc);
            recalcLayout(rc.right, rc.bottom);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_TIMER: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        if (wp == TIMER_ID) {
            // 开发模式+团战：一口气跑完本局
            if (g_app->devMode && g_app->mode == MODE_TEAM_BATTLE) {
                int limit = 0;
                while (!g_app->teamBattle.isGameOver() && limit < 100000) {
                    g_app->teamBattle.step();
                    limit++;
                }
                if (limit >= 100000) {
                    char buf[128]; snprintf(buf, sizeof(buf), "WARNING: step limit 100000 hit! round=%d", g_app->teamBattle.roundNumber());
                    crashLog(__FILE__, __LINE__, buf);
                }
                doStep(hwnd); // 触发结算+自动重置
            } else {
                doStep(hwnd);
            }
        } else if (wp == ANIM_TIMER) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        int mx = LOWORD(lp), my = HIWORD(lp);
        int prev = g_app->hoverPlayer;
        g_app->hoverPlayer = 0;
        int pc = (g_app->mode == MODE_TEAM_BATTLE) ? 10 : g_app->engine.playerCount();
        for (int i = 1; i <= pc; i++) {
            PointF pf = playerPosF(i);
            REAL dx = (REAL)mx - pf.X, dy = (REAL)my - pf.Y;
            if (dx * dx + dy * dy <= (REAL)(g_app->playerR * g_app->playerR)) {
                g_app->hoverPlayer = i;
                break;
            }
        }
        if (g_app->hoverPlayer != prev) InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_KEYDOWN: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        if (wp == 'T' || wp == 't') {
            if (g_app->mode != MODE_TEAM_BATTLE) {
                DBG("T key: start team battle");
                g_app->mode = MODE_TEAM_BATTLE;
                g_app->bettingPhase = false;
                g_app->battleSettled = false;
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
                g_app->arrows.clear(); g_app->cards.clear();

                CharacterPicker picker;
                PigCharacter red[5], blue[5];
                picker.pick(red, blue);
                g_app->odds = picker.odds();

                PigCharacter chars[10];
                for (int i = 0; i < 5; i++) { chars[i] = red[i]; chars[i+5] = blue[i]; }
                g_app->teamBattle.initBattle(chars);

                RECT rc; GetClientRect(hwnd, &rc);
                recalcLayout(rc.right, rc.bottom);
                DBG("T key: layout done, invalidating");
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        if (wp == 'D' || wp == 'd') {
            g_app->devMode = !g_app->devMode;
            if (g_app->devMode) {
                g_app->speedMs = 1;
                if (g_app->running) { KillTimer(hwnd, TIMER_ID); SetTimer(hwnd, TIMER_ID, 1, nullptr); }
            } else {
                g_app->showStats = false;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (wp == 'P' || wp == 'p') {
            g_app->showStats = !g_app->showStats;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (wp == 'C' || wp == 'c') {
            // 切回经典模式
            if (g_app->mode == MODE_TEAM_BATTLE) {
                g_app->mode = MODE_CLASSIC;
                g_app->bettingPhase = false;
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
                g_app->arrows.clear(); g_app->cards.clear();
                g_app->engine.initRandom();
                RECT rc; GetClientRect(hwnd, &rc);
                recalcLayout(rc.right, rc.bottom);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        int mx = LOWORD(lp), my = HIWORD(lp);
        RECT rc; GetClientRect(hwnd, &rc);
        int toolbarY = rc.bottom - g_app->toolbarH;
        int hit = hitTestToolbar(mx, my, rc.right, toolbarY, g_app->toolbarH);
        if (hit == ID_BTN_PLAY || hit == ID_BTN_STEP || hit == ID_BTN_RESET) {
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(hit, 0), 0);
        } else if (hit == ID_SLIDER) {
            int x5 = (int)(rc.right * 0.400);
            int bw5 = (int)(rc.right * 0.185);
            double frac = (double)(mx - x5) / bw5;
            if (frac < 0) frac = 0; if (frac > 1) frac = 1;
            g_app->speedMs = 1 + (int)(frac * 1999);
            if (g_app->running) {
                KillTimer(hwnd, TIMER_ID);
                SetTimer(hwnd, TIMER_ID, g_app->speedMs, nullptr);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_PAINT: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        if (g_app->mode == MODE_TEAM_BATTLE) DBG("WM_PAINT team start");
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        int fullW = rc.right, fullH = rc.bottom;
        int gameH = fullH - g_app->toolbarH;

        // 全窗口统一缓冲区（消灭频闪）
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, fullW, fullH);
        HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);
        Graphics g(memDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);

        // 标题栏（team battle）— 红蓝对比 + 投注池条
        if (g_app->mode == MODE_TEAM_BATTLE) {
            int barH = 56;
            REAL fw = (REAL)fullW, halfFw = fw / 2;
            REAL titleH = (REAL)36, betH = (REAL)20;

            // 红蓝分区背景
            SolidBrush redBg(Color(30, 233, 69, 96));
            SolidBrush blueBg(Color(30, 15, 52, 96));
            g.FillRectangle(&redBg, (REAL)0, (REAL)0, halfFw, titleH);
            g.FillRectangle(&blueBg, halfFw, (REAL)0, halfFw, titleH);
            Pen midPen(AppState::COL_BORDER, 1.0f);
            g.DrawLine(&midPen, halfFw, (REAL)0, halfFw, titleH);

            Font sf(L"Microsoft YaHei", 13, FontStyleBold);
            StringFormat tsf; tsf.SetAlignment(StringAlignmentCenter); tsf.SetLineAlignment(StringAlignmentCenter);
            SolidBrush whBr(AppState::COL_TEXT_PRIMARY);
            int rnd = g_app->teamBattle.roundNumber();

            if (g_app->bettingPhase) {
                Font bf(L"Microsoft YaHei", 16, FontStyleBold);
                WCHAR betMsg[128];
                wsprintfW(betMsg, L"💰 余额:%d | 下注金额:%d | 按[R]押红 %.1f倍 | 按[B]押蓝 %.1f倍 | 数字键改金额",
                    g_app->playerCoins, g_app->betInputAmount,
                    g_app->odds.redOdds(), g_app->odds.blueOdds());
                g.DrawString(betMsg, -1, &bf, RectF((REAL)0, (REAL)0, fw, (REAL)barH), &tsf, &whBr);
            } else if (g_app->teamBattle.isGameOver()) {
                Font tf(L"Microsoft YaHei", 16, FontStyleBold);
                WCHAR wMain[64], wSub[64];
                MultiByteToWideChar(CP_UTF8, 0, g_app->battleTitle.mainTitle.c_str(), -1, wMain, 64);
                MultiByteToWideChar(CP_UTF8, 0, g_app->battleTitle.subTitle.c_str(), -1, wSub, 64);
                WCHAR title[200];
                wsprintfW(title, L"%s  ——  %s", wMain, wSub);
                g.DrawString(title, -1, &tf, RectF((REAL)0, (REAL)0, fw, (REAL)barH), &tsf, &whBr);
            } else {
                WCHAR left[64], right[64], center[32];
                wsprintfW(left,  L"战力%d  赔%.1f", g_app->odds.redPower(), g_app->odds.redOdds());
                wsprintfW(right, L"战力%d  赔%.1f", g_app->odds.bluePower(), g_app->odds.blueOdds());
                wsprintfW(center, L"⚔ 第%d轮", rnd);
                g.DrawString(left,  -1, &sf, RectF((REAL)0, (REAL)0, halfFw, titleH), &tsf, &whBr);
                g.DrawString(right, -1, &sf, RectF(halfFw, (REAL)0, halfFw, titleH), &tsf, &whBr);
                Font cf(L"Microsoft YaHei", 11, FontStyleBold);
                SolidBrush grayBr(AppState::COL_TEXT_MUTED);
                g.DrawString(center, -1, &cf, RectF(halfFw - (REAL)60, (REAL)0, (REAL)120, titleH), &tsf, &grayBr);
            }

            // 投注池可视化条
            int total = g_app->redPool + g_app->bluePool;
            if (total > 0) {
                REAL barY = titleH;
                REAL barFullW = fw;
                REAL redW = barFullW * g_app->redPool / total;
                SolidBrush redBar(AppState::COL_LORD);
                SolidBrush blueBar(AppState::COL_REBEL);
                g.FillRectangle(&redBar, (REAL)0, barY, redW, betH);
                g.FillRectangle(&blueBar, redW, barY, barFullW - redW, betH);
                Pen barPen(AppState::COL_BORDER, 0.8f);
                g.DrawRectangle(&barPen, (REAL)0, barY, barFullW, betH);

                // 标注金额
                Font betFont(L"Microsoft YaHei", 10, FontStyleBold);
                WCHAR betText[80];
                wsprintfW(betText, L"红方: %d币 | 蓝方: %d币 | 余额: %d币",
                    g_app->redPool, g_app->bluePool, g_app->playerCoins);
                g.DrawString(betText, -1, &betFont, RectF((REAL)4, barY, barFullW - (REAL)8, betH), nullptr, &whBr);
            }

            gameH -= barH;
        }

        // 游戏区
        int titleOff = (g_app->mode == MODE_TEAM_BATTLE) ? 56 : 0;
        // 平移坐标系到游戏区
        g.TranslateTransform(0.0f, (REAL)titleOff);
        drawFrameGdi(g, fullW, gameH);
        g.TranslateTransform(0.0f, (REAL)gameH);
        drawToolbarGdi(g, fullW, g_app->toolbarH);

        // 重置坐标变换
        g.ResetTransform();

        // 胜率叠层（P键切换）
        if (g_app->showStats) {
            REAL pw = (REAL)(fullW * 0.75), ph = (REAL)(fullH * 0.78);
            REAL px = ((REAL)fullW - pw) / 2, py = ((REAL)fullH - ph) / 2;
            SolidBrush ovBg(Color(224, 13, 17, 23));
            g.FillRectangle(&ovBg, px, py, pw, ph);
            Pen ovPen(AppState::COL_BORDER, 2.0f);
            g.DrawRectangle(&ovPen, px, py, pw, ph);

            Font hf(L"Microsoft YaHei", 15, FontStyleBold);
            Font rf(L"Microsoft YaHei", 11, FontStyleBold);
            Font sf(L"Microsoft YaHei", 10);
            StringFormat sfC; sfC.SetAlignment(StringAlignmentCenter); sfC.SetLineAlignment(StringAlignmentCenter);
            StringFormat sfL; sfL.SetAlignment(StringAlignmentNear); sfL.SetLineAlignment(StringAlignmentCenter);
            SolidBrush whBr(AppState::COL_TEXT_PRIMARY);
            SolidBrush grBr(AppState::COL_TEXT_MUTED);
            SolidBrush redBr(AppState::COL_LORD);
            SolidBrush grnBr(AppState::COL_LOYAL);

            g.DrawString(L"📊 角色胜率统计", -1, &hf, RectF(px, py, pw, (REAL)26), &sfC, &whBr);

            REAL rowY = py + 30;

            // 摘要行：总场次、红/蓝胜率、先手胜率
            WCHAR summary[200];
            int tg = g_app->totalGames, rw = g_app->redWins, bw = g_app->blueWins;
            int firstPct = tg > 0 ? (rw * 100 / tg) : 0;
            wsprintfW(summary, L"总场次:%d | 红(先手):%d胜 | 蓝(后手):%d胜 | 先手胜率:%d%%",
                tg, rw, bw, firstPct);
            g.DrawString(summary, -1, &sf, RectF(px + (REAL)12, rowY, pw - (REAL)24, (REAL)18), &sfC, &grBr);
            rowY += 22;

            // 列标题
            WCHAR header[128];
            wsprintfW(header, L"%-8s     %4s %3s  %3s  %5s %6s %6s",
                L"角色", L"场", L"胜%", L"活%", L"杀/局", L"伤/局", L"伤/牌");
            g.DrawString(header, -1, &rf, RectF(px + (REAL)14, rowY, pw - (REAL)28, (REAL)18), &sfL, &grBr);
            rowY += 20;

            // 按胜率排序
            int order[CHAR_STAT_COUNT];
            for (int i = 0; i < CHAR_STAT_COUNT; i++) order[i] = i;
            std::sort(order, order + CHAR_STAT_COUNT, [](int a, int b) {
                double ra = g_app->charGames[a] > 0 ? (double)g_app->charWins[a] / g_app->charGames[a] : -1;
                double rb = g_app->charGames[b] > 0 ? (double)g_app->charWins[b] / g_app->charGames[b] : -1;
                return ra < rb;
            });

            for (int j = 0; j < CHAR_STAT_COUNT; j++) {
                int i = order[j];
                if (rowY > py + ph - 26) break;
                int gms = g_app->charGames[i], wns = g_app->charWins[i];
                WCHAR line[128];
                if (gms > 0) {
                    int winPct   = (int)((double)wns / gms * 100 + 0.5);
                    int survPct  = (int)((double)g_app->charSurvive[i] / gms * 100 + 0.5);
                    int ak = (int)((double)g_app->charKills[i] / gms * 100 + 0.5);
                    int ad = (int)((double)g_app->charDamage[i] / gms * 100 + 0.5);
                    int dc = g_app->charCards[i] > 0 ? (int)((double)g_app->charDamage[i] / g_app->charCards[i] * 100 + 0.5) : 0;
                    const wchar_t* nm = charShortW((PigCharacter)(i + 1));
                    int nlen = (int)wcslen(nm);
                    // 中文占2字符宽，补空格对齐
                    WCHAR pad[8] = L"";
                    if (nlen <= 3) wcscpy(pad, L"      ");
                    else if (nlen <= 4) wcscpy(pad, L"    ");
                    wsprintfW(line, L"%s%s%4d %3d%% %3d%% %2d.%02d %3d.%02d %3d.%02d",
                        nm, pad, gms, winPct, survPct,
                        ak/100, ak%100, ad/100, ad%100, dc/100, dc%100);
                } else {
                    wsprintfW(line, L"%-8s %4s", charShortW((PigCharacter)(i + 1)), L"暂无数据");
                }
                SolidBrush& br = (gms > 0 && wns * 2 >= gms) ? grnBr : ((gms > 0) ? redBr : grBr);
                g.DrawString(line, -1, &rf, RectF(px + (REAL)16, rowY, pw - (REAL)32, (REAL)18), &sfL, &br);
                rowY += 20;
            }
            // 底部提示
            WCHAR total[48];
            wsprintfW(total, L"按P关闭");
            g.DrawString(total, -1, &sf, RectF(px, py + ph - (REAL)20, pw, (REAL)16), &sfC, &grBr);
        }

        // 一次 Blit
        BitBlt(hdc, 0, 0, fullW, fullH, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDC);
        EndPaint(hwnd, &ps);
        if (g_app->mode == MODE_TEAM_BATTLE) DBG("WM_PAINT team end");
        return 0;
    }

    case WM_DESTROY: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (g_app) {
            if (g_app->running) KillTimer(hwnd, TIMER_ID);
            KillTimer(hwnd, ANIM_TIMER);
            GdiplusShutdown(g_app->gdiToken);
        }
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
