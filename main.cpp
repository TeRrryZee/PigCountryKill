// ====================================================================
//  猪国杀 可视化模拟器 — 入口点
// ====================================================================
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <cstdlib>
#include <ctime>

#include "app_state.h"
#include "runtime_context.h"
#include "betting_system.h"
#include "betting_round.h"

// 全局 AppState 指针（被所有模块共享）
AppState* g_app = nullptr;
GameRuntimeContext* g_runtime = nullptr;

// 窗口过程（在 ui_window.cpp 中实现）
extern LRESULT CALLBACK mainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

// ==================== 入口 ====================
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    srand((unsigned)time(nullptr));

    // 创建全局状态
    AppState app;
    g_app = &app;
    g_runtime = &app.runtime;

    // 加载持久数据
    g_app->playerCoins = SettlementManager::loadBalance();
    SettlementManager::loadStats(g_app->charWins, g_app->charGames, g_app->charSurvive, g_app->charKills,
        g_app->charDamage, g_app->charRounds, g_app->charCards,
        g_app->redWins, g_app->blueWins, g_app->totalGames);
    // 经典模式启动（按 T 切换斗猪猪，D 切换开发模式）

    // 注册主窗口类
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = mainWndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"PigCountryKillMain";
    RegisterClassExW(&wc);

    // 创建窗口（将 g_app 作为创建参数传递）
    WCHAR titleW[64];
    WCHAR verW[16];
    MultiByteToWideChar(CP_UTF8, 0, APP_VERSION, -1, verW, 16);
    wsprintfW(titleW, L"猪国杀 %s", verW);
    HWND hwnd = CreateWindowExW(0, L"PigCountryKillMain", titleW,
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1150, 780,
        nullptr, nullptr, hInst, &app);  // 传递 AppState 指针

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // 消息循环
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
