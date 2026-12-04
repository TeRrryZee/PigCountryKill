#pragma once
#include <cstdint>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "ui/app_state.h"
#include "ui/d2d_renderer.h"

namespace pig::ui {

struct AppLaunchOptions {
    bool        softwareRender = false;
    bool        perfProbe      = false;
    bool        verifyAssets   = false;
    int         perfFrames     = 300;
    std::string perfOutPath;
    std::string screenshotDir;
    std::string dataDir;
    std::string assetsDir;
};

class AppWindow {
public:
    AppWindow();
    ~AppWindow();

    AppWindow(const AppWindow&) = delete;
    AppWindow& operator=(const AppWindow&) = delete;

    bool create(HINSTANCE hInst, int nCmdShow, const AppLaunchOptions& opts);
    int  runMessageLoop();

    // 自动化验证入口：实机 300 帧耗时探针 & 多场景真机截图套件
    int runPerfProbe(int frameCount);
    int runScreenshotSuite(const std::string& outDir);
    int runVerifyAssets();

private:
    static LRESULT CALLBACK wndProcThunk(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handleMessage(UINT msg, WPARAM wp, LPARAM lp);

    void enableDarkTitleBar();
    float queryWindowDpi() const;
    void recomputeLayout();
    void refreshSnapshot();

    // 模式与对局控制（仅通过 GameEngine / TeamBattleSession / WalletJournal 接口交互）
    void startNewClassicMatch(bool resetSeed = true);
    void startNewTeamMatch(bool resetSeed = true);
    void switchMode(MatchMode newMode);
    void cycleAiPolicy();
    void executeOneStep();
    void ingestEvents(const std::vector<GameEvent>& events, const std::vector<std::string>* commentaryLines);
    void appendLogLine(EventType type, const std::string& text, bool highlight = false);
    void showToast(const std::string& text, double durationSec = 2.6);
    void handleHitClick(const HitZone& hz, float dipX);
    void updateAnimationsAndBetting(double dtSec);
    void updateSliderFromDipX(float dipX);

    HWND        hwnd_        = nullptr;
    HINSTANCE   hInst_       = nullptr;
    float       dpi_         = 96.0f;
    bool        needsRedraw_ = true;
    std::string perfOutPath_;
    AppUiState  state_;
    D2DRenderer renderer_;
};

} // namespace pig::ui
