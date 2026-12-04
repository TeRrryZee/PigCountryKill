#pragma once
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#include "ui/app_state.h"
#include "ui/asset_manager.h"
#include "ui/ui_theme.h"

namespace pig::ui {

class D2DRenderer {
public:
    D2DRenderer();
    ~D2DRenderer();

    D2DRenderer(const D2DRenderer&) = delete;
    D2DRenderer& operator=(const D2DRenderer&) = delete;

    bool initializeFactories();
    void shutdown();

    bool ensureHwndTarget(HWND hwnd, uint32_t pxW, uint32_t pxH, float dpi, bool forceSoftware);
    void resize(uint32_t pxW, uint32_t pxH, float dpi);
    void releaseDeviceResources();

    void reloadAssets();
    AssetManager& assets() { return assets_; }
    const AssetManager& assets() const { return assets_; }

    bool isHardwareActive() const { return isHardwareActive_; }

    // 主窗口实时渲染（自动处理 D2DERR_RECREATE_TARGET 并上报 Present 耗时）
    bool renderHwnd(HWND hwnd, AppUiState& state, double* outPresentMs = nullptr);

    // 复用完全相同的 renderFrame() 管线离屏渲染到 WIC Bitmap 并保存为 PNG（用于真机自动化截图验证）
    bool renderToPng(const AppUiState& state, uint32_t pxW, uint32_t pxH, float dpi,
                     const std::string& outPngPath);

    // 公共基础绘制辅助（供 ui_panels.cpp 共用）
    static D2D1_COLOR_F toD2D(RgbaColor c);
    static D2D1_RECT_F  toRectF(const RectDip& r);
    static std::wstring utf8ToW(const std::string& s);

    void setBrush(ID2D1RenderTarget* rt, RgbaColor c);
    void fillRoundRect(ID2D1RenderTarget* rt, const RectDip& r, float rad, RgbaColor fill);
    void drawRoundRect(ID2D1RenderTarget* rt, const RectDip& r, float rad, RgbaColor stroke, float w = 1.0f);
    void drawText(ID2D1RenderTarget* rt, const std::wstring& text, const RectDip& r,
                  IDWriteTextFormat* fmt, RgbaColor color,
                  DWRITE_TEXT_ALIGNMENT hAlign = DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT vAlign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
                  bool wrap = false);
    void drawCircularAvatar(ID2D1RenderTarget* rt, float cx, float cy, float radius,
                            PigCharacter ch, RgbaColor borderColor, bool dead, AssetManager& am);
    void drawGildedCornerOrnaments(ID2D1RenderTarget* rt, const RectDip& r, float len, RgbaColor c);

    // 无 Emoji 纯矢量图标
    void drawPlayIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c);
    void drawPauseIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c);
    void drawStepIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c);
    void drawResetIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c);
    void drawCoinIcon(ID2D1RenderTarget* rt, float cx, float cy, float r, RgbaColor c);
    void drawHeartOrb(ID2D1RenderTarget* rt, float cx, float cy, float r, bool filled, RgbaColor fillCol);
    void drawSwordIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c);
    void drawShieldIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c);

    // 字体访问器（供 ui_panels.cpp 共用）
    IDWriteTextFormat* fontTitle()   const { return fmtTitle_.get(); }
    IDWriteTextFormat* fontHeading() const { return fmtHeading_.get(); }
    IDWriteTextFormat* fontBody()    const { return fmtBody_.get(); }
    IDWriteTextFormat* fontSmall()   const { return fmtSmall_.get(); }
    IDWriteTextFormat* fontTiny()    const { return fmtTiny_.get(); }
    IDWriteTextFormat* fontNumber()  const { return fmtNumber_.get(); }

private:
    bool createTextFormats();
    void renderFrame(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am);

    // 模块化图层绘制（主战场在 d2d_renderer.cpp，侧栏/押注/详情/模态在 ui_panels.cpp）
    void drawTableBackdrop(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am);
    void drawTopBar(ID2D1RenderTarget* rt, const AppUiState& state);
    void drawBottomBar(ID2D1RenderTarget* rt, const AppUiState& state);
    void drawPlayerCard(ID2D1RenderTarget* rt, const AppUiState& state,
                        const PlayerSnapshotView& pv, const RectDip& cardRc, AssetManager& am);
    void drawCenterDeckAndSpotlight(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am);
    void drawAnimatedArcsAndPopups(ID2D1RenderTarget* rt, const AppUiState& state);

    // 实现于 src/ui/ui_panels.cpp
    void drawSidebarLog(ID2D1RenderTarget* rt, const AppUiState& state);
    void drawBettingPanel(ID2D1RenderTarget* rt, const AppUiState& state);
    void drawDanmakuOverlay(ID2D1RenderTarget* rt, const AppUiState& state);
    void drawInspectorDrawer(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am);
    void drawSettlementModal(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am);
    void drawStatsModal(ID2D1RenderTarget* rt, const AppUiState& state);
    void drawBannerAndToast(ID2D1RenderTarget* rt, const AppUiState& state);

    ComPtr<ID2D1Factory>          d2dFactory_;
    ComPtr<IDWriteFactory>        dwriteFactory_;
    ComPtr<ID2D1HwndRenderTarget> hwndTarget_;
    ComPtr<ID2D1SolidColorBrush>  sharedBrush_;

    ComPtr<IDWriteTextFormat> fmtTitle_;
    ComPtr<IDWriteTextFormat> fmtHeading_;
    ComPtr<IDWriteTextFormat> fmtBody_;
    ComPtr<IDWriteTextFormat> fmtSmall_;
    ComPtr<IDWriteTextFormat> fmtTiny_;
    ComPtr<IDWriteTextFormat> fmtNumber_;

    AssetManager assets_;
    bool         isHardwareActive_ = true;
    float        currentDpi_       = 96.0f;
};

} // namespace pig::ui
