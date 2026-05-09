// ====================================================================
//  ui_window.cpp — 窗口过程、游戏步骤、工具栏管理
// ====================================================================
#include <windows.h>
#include <gdiplus.h>
#include <string>

#include "app_state.h"
#include "ui_render.h"

#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

// ==================== 游戏步骤 ====================
static void doStep(HWND hwnd) {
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
            if (g_app->engine.isGameOver()) return 0;
            if (g_app->running) {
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
            g_app->engine.initRandom();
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
            doStep(hwnd);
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
        for (int i = 1; i <= g_app->engine.playerCount(); i++) {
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
            g_app->speedMs = 200 + (int)(frac * 1800);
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
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        int w = rc.right, h = rc.bottom - g_app->toolbarH;
        drawFrame(hdc, w, h);
        drawToolbar(hdc, w, h);
        EndPaint(hwnd, &ps);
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
