#include "ui/d2d_renderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>

#include "core/cards.h"
#include "core/characters.h"
#include "core/logger.h"
#include "core/versions.h"

namespace pig::ui {

namespace {

RgbaColor identityColor(Identity id) {
    switch (id) {
        case ID_MP: return theme::kCinnabar;
        case ID_ZP: return theme::kJade;
        case ID_FP: return theme::kIndigo;
        case ID_NJ: return theme::kAmber;
    }
    return theme::kTextMuted;
}

const char* aiPolicyShortName(AIPolicyKind k) {
    switch (k) {
        case AIPolicyKind::Smart:         return "智能搜索";
        case AIPolicyKind::TeamAlphaBeta: return "团战搜索";
        case AIPolicyKind::ClassicBelief: return "经典信念";
        case AIPolicyKind::Heuristic:     return "启发式";
        case AIPolicyKind::Random:        return "随机AI";
    }
    return "智能搜索";
}

const char* phaseNameCn(TurnPhase ph) {
    switch (ph) {
        case TurnPhase::Start: return "准备判定";
        case TurnPhase::Draw:  return "摸牌阶段";
        case TurnPhase::Play:  return "出牌阶段";
        case TurnPhase::End:   return "弃牌结束";
    }
    return "";
}

std::string suitSymbolUtf8(Suit s) {
    switch (s) {
        case SUIT_SPADE:   return "♠";
        case SUIT_HEART:   return "♥";
        case SUIT_CLUB:    return "♣";
        case SUIT_DIAMOND: return "♦";
    }
    return "";
}

std::string formatCoins(int64_t coins) {
    std::string s = std::to_string(coins);
    if (s.size() <= 3) return s;
    std::string out;
    int cnt = 0;
    for (int i = static_cast<int>(s.size()) - 1; i >= 0; --i) {
        if (cnt > 0 && cnt % 3 == 0 && s[static_cast<size_t>(i)] != '-') out.push_back(',');
        out.push_back(s[static_cast<size_t>(i)]);
        ++cnt;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

RgbaColor cardAccentColor(CardId cardId) {
    if (cardId >= DECK_SIZE) return theme::kGoldPrimary;
    const char t = cardType(cardId);
    if (t == 'K' || t == 'h' || t == 'l' || t == 'F' || t == 'N' || t == 'W' || t == 'H') return theme::kCinnabar;
    if (t == 'P' || t == 'G') return theme::kJade;
    if (t == 'D' || t == 'J') return theme::kIndigo;
    if (t == 'Z' || t == 'E' || t == 'M' || t == 'm') return theme::kAmber;
    return theme::kPlum;
}

} // namespace

D2DRenderer::D2DRenderer() = default;

D2DRenderer::~D2DRenderer() {
    shutdown();
}

D2D1_COLOR_F D2DRenderer::toD2D(RgbaColor c) {
    return D2D1::ColorF(c.r, c.g, c.b, c.a);
}

D2D1_RECT_F D2DRenderer::toRectF(const RectDip& r) {
    return D2D1::RectF(r.x, r.y, r.right(), r.bottom());
}

std::wstring D2DRenderer::utf8ToW(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

bool D2DRenderer::initializeFactories() {
    if (!d2dFactory_) {
        HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory_.put());
        if (FAILED(hr)) {
            Logger::instance().log(LogLevel::Error, "D2D", "D2D1CreateFactory failed");
            return false;
        }
    }
    if (!dwriteFactory_) {
        HRESULT hr = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dwriteFactory_.put()));
        if (FAILED(hr)) {
            Logger::instance().log(LogLevel::Error, "D2D", "DWriteCreateFactory failed");
            return false;
        }
    }
    if (!assets_.initializeWic()) {
        return false;
    }
    return createTextFormats();
}

bool D2DRenderer::createTextFormats() {
    auto makeFmt = [&](float size, DWRITE_FONT_WEIGHT weight, ComPtr<IDWriteTextFormat>& out) -> bool {
        HRESULT hr = dwriteFactory_->CreateTextFormat(
            L"Microsoft YaHei UI",
            nullptr,
            weight,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            size,
            L"zh-CN",
            out.put());
        if (FAILED(hr)) return false;
        out->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(dwriteFactory_->CreateEllipsisTrimmingSign(out.get(), ellipsis.put()))) {
            DWRITE_TRIMMING trimming{};
            trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
            out->SetTrimming(&trimming, ellipsis.get());
        }
        return true;
    };

    return makeFmt(18.0f, DWRITE_FONT_WEIGHT_BOLD,      fmtTitle_) &&
           makeFmt(14.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, fmtHeading_) &&
           makeFmt(12.5f, DWRITE_FONT_WEIGHT_NORMAL,    fmtBody_) &&
           makeFmt(11.0f, DWRITE_FONT_WEIGHT_MEDIUM,    fmtSmall_) &&
           makeFmt(9.5f,  DWRITE_FONT_WEIGHT_MEDIUM,    fmtTiny_) &&
           makeFmt(16.0f, DWRITE_FONT_WEIGHT_BOLD,      fmtNumber_);
}

void D2DRenderer::releaseDeviceResources() {
    assets_.releaseDeviceResources();
    sharedBrush_.reset();
    hwndTarget_.reset();
}

void D2DRenderer::shutdown() {
    releaseDeviceResources();
    assets_.shutdown();
    fmtTitle_.reset();
    fmtHeading_.reset();
    fmtBody_.reset();
    fmtSmall_.reset();
    fmtTiny_.reset();
    fmtNumber_.reset();
    dwriteFactory_.reset();
    d2dFactory_.reset();
}

bool D2DRenderer::ensureHwndTarget(HWND hwnd, uint32_t pxW, uint32_t pxH, float dpi, bool forceSoftware) {
    if (!d2dFactory_ && !initializeFactories()) return false;
    if (hwndTarget_) return true;

    const D2D1_SIZE_U sz = D2D1::SizeU(std::max<uint32_t>(1, pxW), std::max<uint32_t>(1, pxH));
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps =
        D2D1::HwndRenderTargetProperties(hwnd, sz, D2D1_PRESENT_OPTIONS_NONE);

    HRESULT hr = E_FAIL;
    if (!forceSoftware) {
        D2D1_RENDER_TARGET_PROPERTIES hwProps = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_HARDWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
            dpi, dpi);
        hr = d2dFactory_->CreateHwndRenderTarget(hwProps, hwndProps, hwndTarget_.put());
        isHardwareActive_ = SUCCEEDED(hr);
    }

    if (FAILED(hr)) {
        // 自动软件渲染回退（或用户显式 --software-render）
        D2D1_RENDER_TARGET_PROPERTIES swProps = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
            dpi, dpi);
        hr = d2dFactory_->CreateHwndRenderTarget(swProps, hwndProps, hwndTarget_.put());
        isHardwareActive_ = false;
        if (FAILED(hr)) {
            Logger::instance().log(LogLevel::Error, "D2D", "Both HW and SW CreateHwndRenderTarget failed");
            return false;
        }
        Logger::instance().log(LogLevel::Info, "D2D", "Using Direct2D SOFTWARE render target fallback");
    }

    currentDpi_ = dpi;
    hwndTarget_->SetDpi(dpi, dpi);
    hwndTarget_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    hwndTarget_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    hwndTarget_->CreateSolidColorBrush(toD2D(theme::kTextPrimary), sharedBrush_.put());
    assets_.reloadAll(hwndTarget_.get());
    return true;
}

void D2DRenderer::resize(uint32_t pxW, uint32_t pxH, float dpi) {
    currentDpi_ = dpi;
    if (!hwndTarget_) return;
    hwndTarget_->SetDpi(dpi, dpi);
    hwndTarget_->Resize(D2D1::SizeU(std::max<uint32_t>(1, pxW), std::max<uint32_t>(1, pxH)));
}

void D2DRenderer::reloadAssets() {
    if (hwndTarget_) {
        assets_.reloadAll(hwndTarget_.get());
    }
}

void D2DRenderer::setBrush(ID2D1RenderTarget* rt, RgbaColor c) {
    if (!sharedBrush_) {
        rt->CreateSolidColorBrush(toD2D(c), sharedBrush_.put());
    } else {
        sharedBrush_->SetColor(toD2D(c));
    }
}

void D2DRenderer::fillRoundRect(ID2D1RenderTarget* rt, const RectDip& r, float rad, RgbaColor fill) {
    setBrush(rt, fill);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(toRectF(r), rad, rad);
    rt->FillRoundedRectangle(rr, sharedBrush_.get());
}

void D2DRenderer::drawRoundRect(ID2D1RenderTarget* rt, const RectDip& r, float rad, RgbaColor stroke, float w) {
    setBrush(rt, stroke);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(toRectF(r), rad, rad);
    rt->DrawRoundedRectangle(rr, sharedBrush_.get(), w);
}

void D2DRenderer::drawText(ID2D1RenderTarget* rt, const std::wstring& text, const RectDip& r,
                           IDWriteTextFormat* fmt, RgbaColor color,
                           DWRITE_TEXT_ALIGNMENT hAlign, DWRITE_PARAGRAPH_ALIGNMENT vAlign, bool wrap) {
    if (!fmt || text.empty() || r.w <= 1.0f || r.h <= 1.0f) return;
    fmt->SetTextAlignment(hAlign);
    fmt->SetParagraphAlignment(vAlign);
    fmt->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    setBrush(rt, color);
    rt->DrawText(text.c_str(), static_cast<UINT32>(text.size()), fmt, toRectF(r),
                 sharedBrush_.get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void D2DRenderer::drawGildedCornerOrnaments(ID2D1RenderTarget* rt, const RectDip& r, float len, RgbaColor c) {
    setBrush(rt, c);
    const float x0 = r.x + 1.0f, y0 = r.y + 1.0f, x1 = r.right() - 1.0f, y1 = r.bottom() - 1.0f;
    // 左上
    rt->DrawLine(D2D1::Point2F(x0, y0 + len), D2D1::Point2F(x0, y0), sharedBrush_.get(), 1.6f);
    rt->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x0 + len, y0), sharedBrush_.get(), 1.6f);
    // 右上
    rt->DrawLine(D2D1::Point2F(x1 - len, y0), D2D1::Point2F(x1, y0), sharedBrush_.get(), 1.6f);
    rt->DrawLine(D2D1::Point2F(x1, y0), D2D1::Point2F(x1, y0 + len), sharedBrush_.get(), 1.6f);
    // 左下
    rt->DrawLine(D2D1::Point2F(x0, y1 - len), D2D1::Point2F(x0, y1), sharedBrush_.get(), 1.6f);
    rt->DrawLine(D2D1::Point2F(x0, y1), D2D1::Point2F(x0 + len, y1), sharedBrush_.get(), 1.6f);
    // 右下
    rt->DrawLine(D2D1::Point2F(x1 - len, y1), D2D1::Point2F(x1, y1), sharedBrush_.get(), 1.6f);
    rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x1, y1 - len), sharedBrush_.get(), 1.6f);
}

void D2DRenderer::drawCircularAvatar(ID2D1RenderTarget* rt, float cx, float cy, float radius,
                                     PigCharacter ch, RgbaColor borderColor, bool dead, AssetManager& am) {
    const D2D1_ELLIPSE ell = D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius);
    ID2D1Bitmap* bmp = am.avatarFor(ch);

    if (bmp) {
        const D2D1_SIZE_F bsz = bmp->GetSize();
        const float diam = radius * 2.0f;
        const float sx = (bsz.width > 0.0f) ? (diam / bsz.width) : 1.0f;
        const float sy = (bsz.height > 0.0f) ? (diam / bsz.height) : 1.0f;

        ComPtr<ID2D1BitmapBrush> bmpBrush;
        const D2D1_BITMAP_BRUSH_PROPERTIES bprops =
            D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        const D2D1_BRUSH_PROPERTIES props =
            D2D1::BrushProperties(dead ? 0.38f : 1.0f,
                                  D2D1::Matrix3x2F::Scale(sx, sy) *
                                  D2D1::Matrix3x2F::Translation(cx - radius, cy - radius));
        if (SUCCEEDED(rt->CreateBitmapBrush(bmp, bprops, props, bmpBrush.put()))) {
            rt->FillEllipse(ell, bmpBrush.get());
        }
    } else {
        // 精致国风墨金矢量印章兜底（无对应 PNG 时保持零违和视觉）
        setBrush(rt, theme::kPanelLacquer);
        rt->FillEllipse(ell, sharedBrush_.get());

        const D2D1_ELLIPSE inner = D2D1::Ellipse(D2D1::Point2F(cx, cy), radius - 3.0f, radius - 3.0f);
        RgbaColor sealBg = borderColor;
        sealBg.a = dead ? 0.12f : 0.24f;
        setBrush(rt, sealBg);
        rt->FillEllipse(inner, sharedBrush_.get());

        RgbaColor innerRing = theme::kGoldDim;
        innerRing.a = dead ? 0.25f : 0.70f;
        setBrush(rt, innerRing);
        rt->DrawEllipse(inner, sharedBrush_.get(), 1.0f);

        std::wstring glyph = utf8ToW(charName(ch));
        if (glyph.size() > 1) glyph = glyph.substr(0, 1);
        const RectDip txtRc = { cx - radius, cy - radius, radius * 2.0f, radius * 2.0f };
        RgbaColor txtCol = dead ? theme::kTextMuted : theme::kGoldBright;
        drawText(rt, glyph, txtRc, fmtTitle_.get(), txtCol,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    if (dead) {
        setBrush(rt, theme::kDeadTint);
        rt->FillEllipse(ell, sharedBrush_.get());
    }

    // 外描金圈
    setBrush(rt, dead ? theme::kBorderSubtle : borderColor);
    rt->DrawEllipse(ell, sharedBrush_.get(), 2.0f);
}

// ==================== 纯矢量图标绘制（零 Emoji） ====================
void D2DRenderer::drawPlayIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c) {
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(d2dFactory_->CreatePathGeometry(geo.put()))) return;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(sink.put()))) return;
    sink->BeginFigure(D2D1::Point2F(cx - sz * 0.35f, cy - sz * 0.45f), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(D2D1::Point2F(cx + sz * 0.50f, cy));
    sink->AddLine(D2D1::Point2F(cx - sz * 0.35f, cy + sz * 0.45f));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    setBrush(rt, c);
    rt->FillGeometry(geo.get(), sharedBrush_.get());
}

void D2DRenderer::drawPauseIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c) {
    setBrush(rt, c);
    const float bw = sz * 0.24f;
    const float bh = sz * 0.78f;
    rt->FillRectangle(D2D1::RectF(cx - bw * 1.4f, cy - bh * 0.5f, cx - bw * 0.4f, cy + bh * 0.5f), sharedBrush_.get());
    rt->FillRectangle(D2D1::RectF(cx + bw * 0.4f, cy - bh * 0.5f, cx + bw * 1.4f, cy + bh * 0.5f), sharedBrush_.get());
}

void D2DRenderer::drawStepIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c) {
    drawPlayIcon(rt, cx - sz * 0.14f, cy, sz * 0.85f, c);
    setBrush(rt, c);
    rt->FillRectangle(D2D1::RectF(cx + sz * 0.30f, cy - sz * 0.38f, cx + sz * 0.48f, cy + sz * 0.38f), sharedBrush_.get());
}

void D2DRenderer::drawResetIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c) {
    setBrush(rt, c);
    const float r = sz * 0.38f;
    rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), sharedBrush_.get(), 1.8f);
    rt->DrawLine(D2D1::Point2F(cx + r * 0.2f, cy - r - 2.0f), D2D1::Point2F(cx + r + 2.0f, cy - r * 0.4f), sharedBrush_.get(), 1.8f);
}

void D2DRenderer::drawCoinIcon(ID2D1RenderTarget* rt, float cx, float cy, float r, RgbaColor c) {
    setBrush(rt, c);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), sharedBrush_.get());
    setBrush(rt, theme::kBgObsidian);
    const float hole = r * 0.36f;
    rt->FillRectangle(D2D1::RectF(cx - hole, cy - hole, cx + hole, cy + hole), sharedBrush_.get());
}

void D2DRenderer::drawHeartOrb(ID2D1RenderTarget* rt, float cx, float cy, float r, bool filled, RgbaColor fillCol) {
    const D2D1_ELLIPSE e = D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r);
    if (filled) {
        setBrush(rt, fillCol);
        rt->FillEllipse(e, sharedBrush_.get());
        // 顶部微小玉石高光
        setBrush(rt, hexColor(0xFFFFFF, 0.35f));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - r * 0.25f, cy - r * 0.25f), r * 0.32f, r * 0.26f), sharedBrush_.get());
    } else {
        setBrush(rt, hexColor(0x0B0D12, 0.90f));
        rt->FillEllipse(e, sharedBrush_.get());
        setBrush(rt, theme::kBorderSubtle);
        rt->DrawEllipse(e, sharedBrush_.get(), 1.1f);
    }
}

void D2DRenderer::drawSwordIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c) {
    setBrush(rt, c);
    rt->DrawLine(D2D1::Point2F(cx - sz * 0.42f, cy + sz * 0.42f), D2D1::Point2F(cx + sz * 0.42f, cy - sz * 0.42f), sharedBrush_.get(), 1.8f);
    rt->DrawLine(D2D1::Point2F(cx - sz * 0.30f, cy + sz * 0.08f), D2D1::Point2F(cx - sz * 0.08f, cy + sz * 0.30f), sharedBrush_.get(), 1.8f);
}

void D2DRenderer::drawShieldIcon(ID2D1RenderTarget* rt, float cx, float cy, float sz, RgbaColor c) {
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(d2dFactory_->CreatePathGeometry(geo.put()))) return;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(sink.put()))) return;
    sink->BeginFigure(D2D1::Point2F(cx, cy - sz * 0.45f), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(D2D1::Point2F(cx + sz * 0.40f, cy - sz * 0.25f));
    sink->AddLine(D2D1::Point2F(cx + sz * 0.30f, cy + sz * 0.22f));
    sink->AddLine(D2D1::Point2F(cx, cy + sz * 0.46f));
    sink->AddLine(D2D1::Point2F(cx - sz * 0.30f, cy + sz * 0.22f));
    sink->AddLine(D2D1::Point2F(cx - sz * 0.40f, cy - sz * 0.25f));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    setBrush(rt, c);
    rt->DrawGeometry(geo.get(), sharedBrush_.get(), 1.5f);
}

// ==================== 帧绘制管线 ====================
bool D2DRenderer::renderHwnd(HWND hwnd, AppUiState& state, double* outPresentMs) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const uint32_t pxW = static_cast<uint32_t>(std::max<LONG>(1, rc.right - rc.left));
    const uint32_t pxH = static_cast<uint32_t>(std::max<LONG>(1, rc.bottom - rc.top));

    if (!ensureHwndTarget(hwnd, pxW, pxH, currentDpi_, state.softwareRender)) {
        return false;
    }

    hwndTarget_->BeginDraw();
    renderFrame(hwndTarget_.get(), state, assets_);

    const auto tPreEnd = SteadyClock::now();
    const HRESULT hr = hwndTarget_->EndDraw();
    const auto tPostEnd = SteadyClock::now();
    if (outPresentMs) {
        *outPresentMs = std::chrono::duration<double, std::milli>(tPostEnd - tPreEnd).count();
    }

    if (hr == D2DERR_RECREATE_TARGET) {
        Logger::instance().log(LogLevel::Warn, "D2D", "D2DERR_RECREATE_TARGET received; recreating device resources");
        releaseDeviceResources();
        return false;
    }
    return SUCCEEDED(hr);
}

bool D2DRenderer::renderToPng(const AppUiState& state, uint32_t pxW, uint32_t pxH, float dpi,
                              const std::string& outPngPath) {
    if (!d2dFactory_ && !initializeFactories()) return false;
    if (!assets_.wicFactory()) return false;

    ComPtr<IWICBitmap> wicBmp;
    HRESULT hr = assets_.wicFactory()->CreateBitmap(
        pxW, pxH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, wicBmp.put());
    if (FAILED(hr)) return false;

    const D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi, dpi);

    ComPtr<ID2D1RenderTarget> wicRt;
    hr = d2dFactory_->CreateWicBitmapRenderTarget(wicBmp.get(), rtProps, wicRt.put());
    if (FAILED(hr)) return false;

    wicRt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    wicRt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    // 临时切换 sharedBrush 与 AssetManager 绑定至该离屏 RT
    ComPtr<ID2D1SolidColorBrush> savedBrush = std::move(sharedBrush_);
    wicRt->CreateSolidColorBrush(toD2D(theme::kTextPrimary), sharedBrush_.put());

    AssetManager offscreenAssets;
    offscreenAssets.initializeWic();
    offscreenAssets.setExternalRoot(assets_.externalRoot());
    offscreenAssets.reloadAll(wicRt.get());

    wicRt->BeginDraw();
    renderFrame(wicRt.get(), state, offscreenAssets);
    hr = wicRt->EndDraw();

    offscreenAssets.shutdown();
    sharedBrush_ = std::move(savedBrush);

    if (FAILED(hr)) return false;
    return AssetManager::saveWicBitmapToPng(assets_.wicFactory(), wicBmp.get(), outPngPath);
}

void D2DRenderer::renderFrame(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am) {
    rt->Clear(toD2D(theme::kBgObsidian));

    drawTableBackdrop(rt, state, am);
    drawCenterDeckAndSpotlight(rt, state, am);

    // 渲染所有席位玩家卡（仅读 state.snapshot）
    for (const auto& pv : state.snapshot.players) {
        const PlayerId pid = pv.pub.id;
        if (pid >= 1 && pid <= kMaxPlayers) {
            const RectDip& cardRc = state.layout.playerCards[pid];
            if (cardRc.w > 1.0f && cardRc.h > 1.0f) {
                drawPlayerCard(rt, state, pv, cardRc, am);
            }
        }
    }

    drawAnimatedArcsAndPopups(rt, state);

    if (state.mode == MatchMode::TeamBattle && state.bettingPhase) {
        drawBettingPanel(rt, state);
    }
    if (state.mode == MatchMode::TeamBattle && !state.danmaku.empty()) {
        drawDanmakuOverlay(rt, state);
    }

    drawSidebarLog(rt, state);
    drawTopBar(rt, state);
    drawBottomBar(rt, state);

    if (state.activeModal == ActiveModal::None && state.inspectorPlayerId() > 0) {
        drawInspectorDrawer(rt, state, am);
    }
    if (state.activeModal == ActiveModal::Settlement) {
        drawSettlementModal(rt, state, am);
    } else if (state.activeModal == ActiveModal::Stats) {
        drawStatsModal(rt, state);
    }

    drawBannerAndToast(rt, state);
}

void D2DRenderer::drawTableBackdrop(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am) {
    const RectDip& ar = state.layout.arenaRect;
    ID2D1Bitmap* bg = am.tableBg();
    if (bg) {
        rt->DrawBitmap(bg, toRectF(ar), 0.92f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    } else {
        fillRoundRect(rt, ar, 0.0f, theme::kBgObsidian);
        const D2D1_ELLIPSE ring = D2D1::Ellipse(
            D2D1::Point2F(ar.centerX(), ar.centerY()),
            std::min(ar.w, ar.h) * 0.34f,
            std::min(ar.w, ar.h) * 0.34f);
        setBrush(rt, hexColor(0xD4AF6A, 0.16f));
        rt->DrawEllipse(ring, sharedBrush_.get(), 1.5f);
    }

    // 战桌内框描金角纹
    const RectDip innerFrame = { ar.x + 6.0f, ar.y + 6.0f, ar.w - 12.0f, ar.h - 12.0f };
    drawRoundRect(rt, innerFrame, 8.0f, hexColor(0xD4AF6A, 0.22f), 1.0f);
    drawGildedCornerOrnaments(rt, innerFrame, 16.0f, hexColor(0xD4AF6A, 0.65f));

    // 5v5 团战左右红蓝阵营光带区分
    if (state.mode == MatchMode::TeamBattle) {
        const RectDip redBand  = { ar.x + 8.0f, ar.y + 8.0f, 3.0f, ar.h - 16.0f };
        const RectDip blueBand = { ar.right() - 11.0f, ar.y + 8.0f, 3.0f, ar.h - 16.0f };
        fillRoundRect(rt, redBand, 1.5f, hexColor(0xD9434E, 0.72f));
        fillRoundRect(rt, blueBand, 1.5f, hexColor(0x3B82C4, 0.72f));
    }
}

void D2DRenderer::drawTopBar(ID2D1RenderTarget* rt, const AppUiState& state) {
    const RectDip& tb = state.layout.topBar;
    fillRoundRect(rt, tb, 0.0f, theme::kPanelLacquer);
    setBrush(rt, theme::kGoldDim);
    rt->DrawLine(D2D1::Point2F(tb.x, tb.bottom() - 1.0f),
                 D2D1::Point2F(tb.right(), tb.bottom() - 1.0f), sharedBrush_.get(), 1.0f);

    // 品牌徽章
    const float pad = state.layout.compact ? 8.0f : 12.0f;
    drawCoinIcon(rt, pad + 11.0f, tb.centerY(), 9.0f, theme::kGoldPrimary);
    const RectDip brandRc = { pad + 26.0f, tb.y, state.layout.compact ? 112.0f : 136.0f, tb.h };
    drawText(rt, utf8ToW(std::string("猪国杀 ") + APP_VERSION), brandRc, fmtTitle_.get(), theme::kGoldBright);

    auto drawBtn = [&](HitId id, const std::string& label, bool active, RgbaColor accent, bool enabled = true) {
        for (const auto& hz : state.layout.hitZones) {
            if (hz.id != id) continue;
            const bool hov = (state.hoveredHit == id) && enabled;
            RgbaColor bg = active ? accent : (hov ? theme::kSurfaceHover : theme::kSurfaceCard);
            if (!enabled) bg = hexColor(0x14171F, 0.65f);
            RgbaColor bd = active ? theme::kGoldBright : (hov ? theme::kGoldPrimary : theme::kBorderSubtle);
            RgbaColor fg = active ? theme::kBgObsidian : (enabled ? theme::kTextPrimary : theme::kTextMuted);
            if (active && (accent.r > 0.7f && accent.g < 0.4f)) fg = theme::kTextPrimary;
            fillRoundRect(rt, hz.rect, 6.0f, bg);
            drawRoundRect(rt, hz.rect, 6.0f, bd, active ? 1.4f : 1.0f);
            drawText(rt, utf8ToW(label), hz.rect, fmtSmall_.get(), fg,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
    };

    drawBtn(HitId::TabClassic,    "经典身份", state.mode == MatchMode::Classic,    theme::kGoldPrimary);
    drawBtn(HitId::TabTeamBattle, "斗猪猪 5v5", state.mode == MatchMode::TeamBattle, theme::kCinnabar);

    if (state.mode == MatchMode::Classic) {
        drawBtn(HitId::BtnPlayerCountMinus, "-", false, theme::kGoldPrimary, state.classicPlayerCount > 5);
        drawBtn(HitId::BtnPlayerCountPlus,  "+", false, theme::kGoldPrimary, state.classicPlayerCount < 10);
        // 在 - 与 + 中间显示人数
        for (const auto& hz : state.layout.hitZones) {
            if (hz.id == HitId::BtnPlayerCountMinus) {
                const RectDip lbl = { hz.rect.right(), hz.rect.y, 44.0f, hz.rect.h };
                drawText(rt, utf8ToW(std::to_string(state.classicPlayerCount) + "人"), lbl, fmtSmall_.get(),
                         theme::kGoldBright, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                break;
            }
        }
    }

    drawBtn(HitId::BtnAiPolicyCycle, aiPolicyShortName(state.aiKind), false, theme::kPlum);

    // 救济豆/余额胶囊
    const bool canRelief = state.wallet.canClaimRelief();
    drawBtn(HitId::BtnClaimRelief, canRelief ? "救济+2000" : ("币 " + formatCoins(state.wallet.balance())),
            canRelief, theme::kJade, true);
    drawBtn(HitId::BtnStatsModal,   "战绩(P)", state.activeModal == ActiveModal::Stats, theme::kGoldPrimary);
    drawBtn(HitId::BtnExportReplay, "回放",    false, theme::kIndigo);
    drawBtn(HitId::BtnDevMode,      state.devMode ? "极速中" : "极速(D)", state.devMode, theme::kAmber);

    // 中央回合与牌堆状态胶囊（仅当窗口有足够空间时显示，避免窄屏重叠）
    float leftEnd = 360.0f;
    float rightStart = tb.w - 300.0f;
    for (const auto& hz : state.layout.hitZones) {
        if (hz.id == HitId::BtnAiPolicyCycle) leftEnd = hz.rect.right() + 10.0f;
        if (hz.id == HitId::BtnClaimRelief)   rightStart = hz.rect.x - 10.0f;
    }
    if (rightStart - leftEnd >= 160.0f) {
        const RectDip pill = { leftEnd, tb.y + (tb.h - 28.0f) * 0.5f, rightStart - leftEnd, 28.0f };
        fillRoundRect(rt, pill, 14.0f, hexColor(0x0D1018, 0.88f));
        drawRoundRect(rt, pill, 14.0f, theme::kGoldDim, 1.0f);
        std::string info = "第" + std::to_string(state.snapshot.round) + "/" +
                           std::to_string(state.snapshot.maxRounds) + "轮 · " +
                           (state.bettingPhase ? "押注倒计时" : phaseNameCn(state.snapshot.phase));
        if (pill.w >= 260.0f) {
            info += "  |  牌堆 " + std::to_string(state.snapshot.drawPileSize) +
                    " / 弃 " + std::to_string(state.snapshot.discardPileSize);
        }
        drawText(rt, utf8ToW(info), pill, fmtSmall_.get(), theme::kTextSecondary,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

void D2DRenderer::drawBottomBar(ID2D1RenderTarget* rt, const AppUiState& state) {
    const RectDip& bb = state.layout.bottomBar;
    fillRoundRect(rt, bb, 0.0f, theme::kPanelLacquer);
    setBrush(rt, theme::kGoldDim);
    rt->DrawLine(D2D1::Point2F(bb.x, bb.y), D2D1::Point2F(bb.right(), bb.y), sharedBrush_.get(), 1.0f);

    auto drawCtrl = [&](HitId id, const std::string& label, bool primary) {
        for (const auto& hz : state.layout.hitZones) {
            if (hz.id != id) continue;
            const bool hov = (state.hoveredHit == id);
            const RgbaColor bg = primary ? theme::kGoldPrimary : (hov ? theme::kSurfaceHover : theme::kSurfaceCard);
            const RgbaColor bd = primary ? theme::kGoldBright : (hov ? theme::kGoldPrimary : theme::kBorderSubtle);
            const RgbaColor fg = primary ? theme::kBgObsidian : theme::kTextPrimary;
            fillRoundRect(rt, hz.rect, 6.0f, bg);
            drawRoundRect(rt, hz.rect, 6.0f, bd, 1.1f);

            const float iconX = hz.rect.x + 15.0f;
            const float iconY = hz.rect.centerY();
            if (id == HitId::BtnPlayPause) {
                if (state.scheduler.isRunning()) drawPauseIcon(rt, iconX, iconY, 12.0f, fg);
                else drawPlayIcon(rt, iconX, iconY, 12.0f, fg);
            } else if (id == HitId::BtnStep) {
                drawStepIcon(rt, iconX, iconY, 12.0f, fg);
            } else if (id == HitId::BtnReset) {
                drawResetIcon(rt, iconX, iconY, 12.0f, fg);
            }
            const RectDip txtRc = { hz.rect.x + (id == HitId::BtnReloadAssets ? 4.0f : 24.0f),
                                    hz.rect.y,
                                    hz.rect.w - (id == HitId::BtnReloadAssets ? 8.0f : 28.0f),
                                    hz.rect.h };
            drawText(rt, utf8ToW(label), txtRc, fmtSmall_.get(), fg,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
    };

    drawCtrl(HitId::BtnPlayPause,    state.scheduler.isRunning() ? "暂停" : "开始", true);
    drawCtrl(HitId::BtnStep,         "单步", false);
    drawCtrl(HitId::BtnReset,        "重开", false);
    drawCtrl(HitId::BtnReloadAssets, "刷新素材(F5)", false);

    // 速度滑块与标签
    const RectDip& trk = state.layout.speedSliderTrack;
    const RectDip spdTitle = { trk.x - 42.0f, bb.y, 38.0f, bb.h };
    drawText(rt, L"速度", spdTitle, fmtSmall_.get(), theme::kTextSecondary,
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    fillRoundRect(rt, trk, 3.0f, theme::kSurfaceCard);
    const float knobX = state.layout.dipXFromSpeedMs(state.scheduler.speedMs());
    const RectDip filledTrk = { trk.x, trk.y, std::max(4.0f, knobX - trk.x), trk.h };
    fillRoundRect(rt, filledTrk, 3.0f, theme::kGoldPrimary);
    drawRoundRect(rt, trk, 3.0f, theme::kBorderSubtle, 1.0f);

    const float knobR = state.draggingSpeed ? 8.5f : 7.0f;
    setBrush(rt, theme::kGoldBright);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, trk.centerY()), knobR, knobR), sharedBrush_.get());
    setBrush(rt, theme::kBgObsidian);
    rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, trk.centerY()), knobR, knobR), sharedBrush_.get(), 1.5f);

    // 速度值 + 渲染后端与 FPS 诊断徽章
    std::ostringstream oss;
    oss << state.scheduler.speedMs() << "ms";
    if (state.scheduler.speedMs() <= 5 || state.devMode) oss << " 极速";
    oss << "  |  " << (state.isHardwareActive ? "D2D HW" : "D2D SW")
        << " " << static_cast<int>(std::lround(state.scheduler.smoothedFps())) << "fps";
    const RectDip spdVal = { trk.right() + 12.0f, bb.y, 196.0f, bb.h };
    drawText(rt, utf8ToW(oss.str()), spdVal, fmtSmall_.get(), theme::kTextSecondary);
}

void D2DRenderer::drawPlayerCard(ID2D1RenderTarget* rt, const AppUiState& state,
                                 const PlayerSnapshotView& pv, const RectDip& rc, AssetManager& am) {
    const bool isCurrent = (state.snapshot.currentPlayer == pv.pub.id) &&
                           (state.snapshot.termination == MatchTermination::Ongoing);
    const bool isHovered = (state.hoverPlayer == pv.pub.id || state.pinnedPlayer == pv.pub.id);
    const bool dead      = !pv.pub.alive;

    RgbaColor accent = theme::kGoldPrimary;
    if (state.mode == MatchMode::TeamBattle) {
        accent = (pv.pub.team == TeamId::Red) ? theme::kCinnabar : theme::kIndigo;
    } else {
        accent = identityColor(pv.identity);
    }

    // 活跃回合外发光描边
    if (isCurrent && !dead) {
        const RectDip glow = { rc.x - 2.5f, rc.y - 2.5f, rc.w + 5.0f, rc.h + 5.0f };
        drawRoundRect(rt, glow, 10.0f, hexColor(0xF2D28B, 0.55f), 2.5f);
    }

    fillRoundRect(rt, rc, 8.0f, dead ? hexColor(0x11131A, 0.85f) : (isHovered ? theme::kSurfaceHover : theme::kSurfaceCard));
    drawRoundRect(rt, rc, 8.0f, isCurrent ? theme::kGoldBright : (isHovered ? theme::kGoldPrimary : accent),
                  isCurrent ? 1.8f : 1.15f);

    // 圆形 Q 版猪将头像（窄卡自适应收缩半径，为角色全名留出充足空间）
    const bool narrowCard = (rc.w < 190.0f);
    const float avR  = narrowCard ? std::clamp(rc.h * 0.28f, 18.0f, 24.0f)
                                  : std::clamp(rc.h * 0.34f, 22.0f, 32.0f);
    const float avCx = rc.x + avR + (narrowCard ? 6.0f : 8.0f);
    const float avCy = rc.centerY();
    drawCircularAvatar(rt, avCx, avCy, avR, pv.pub.character, isCurrent ? theme::kGoldBright : accent, dead, am);

    // 身份 / 站位徽章（贴在头像左下角）
    std::string badgeTxt;
    if (state.mode == MatchMode::TeamBattle) {
        badgeTxt = (pv.pub.team == TeamId::Red ? "红" : "蓝") + std::to_string(pv.pub.teamSlot > 0 ? pv.pub.teamSlot : pv.pub.id);
    } else {
        badgeTxt = identityName(pv.identity);
        if (badgeTxt.size() >= 3) badgeTxt = badgeTxt.substr(0, 3); // 单汉字 "主"/"忠"/"反"/"内"
    }
    const float badgeW = narrowCard ? 20.0f : 26.0f;
    const RectDip badgeRc = { avCx - avR, avCy + avR - 13.0f, badgeW, 14.0f };
    fillRoundRect(rt, badgeRc, 4.0f, dead ? theme::kBorderSubtle : accent);
    drawText(rt, utf8ToW(badgeTxt), badgeRc, fmtTiny_.get(), theme::kTextPrimary,
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    // 右侧信息区
    const float infoX = avCx + avR + (narrowCard ? 6.0f : 8.0f);
    const float infoW = std::max(40.0f, rc.right() - infoX - 5.0f);

    // 第 1 行：角色名（窄卡用紧凑字号显示完整名字，手牌胶囊移至右下角防截断）
    if (narrowCard) {
        const RectDip nameRc = { infoX, rc.y + 6.0f, infoW, 19.0f };
        const std::string title = std::to_string(pv.pub.id) + "·" + charName(pv.pub.character);
        drawText(rt, utf8ToW(title), nameRc, fmtSmall_.get(), dead ? theme::kTextMuted : theme::kTextPrimary);
    } else {
        const RectDip nameRc = { infoX, rc.y + 6.0f, infoW - 34.0f, 20.0f };
        const std::string title = "#" + std::to_string(pv.pub.id) + " " + charName(pv.pub.character);
        drawText(rt, utf8ToW(title), nameRc, fmtHeading_.get(), dead ? theme::kTextMuted : theme::kTextPrimary);

        const RectDip handBadge = { rc.right() - 36.0f, rc.y + 6.0f, 30.0f, 18.0f };
        fillRoundRect(rt, handBadge, 4.0f, hexColor(0x0D1018, 0.90f));
        drawRoundRect(rt, handBadge, 4.0f, theme::kGoldDim, 0.9f);
        drawText(rt, utf8ToW(std::to_string(pv.pub.handCount) + "牌"), handBadge, fmtTiny_.get(),
                 theme::kGoldBright, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    // 第 2 行：玉石体力珠（最多绘制 5 颗，严格保证在卡片内部不溢出）
    const float hpY = rc.y + (narrowCard ? 35.0f : 34.0f);
    const int maxOrbs = std::min(5, std::max(1, pv.pub.maxHp));
    const float orbR = narrowCard ? 3.8f : ((rc.h < 82.0f) ? 4.4f : 5.2f);
    const float orbStep = orbR * (narrowCard ? 2.35f : 2.55f);
    const RgbaColor hpCol = (pv.pub.hp <= 1) ? theme::kCinnabar
                                             : ((pv.pub.hp == 2) ? theme::kAmber : theme::kJade);
    for (int i = 0; i < maxOrbs; ++i) {
        drawHeartOrb(rt, infoX + orbR + static_cast<float>(i) * orbStep, hpY, orbR, i < pv.pub.hp, hpCol);
    }
    const float numX = infoX + static_cast<float>(maxOrbs) * orbStep + 3.0f;
    const float numW = rc.right() - numX - 4.0f;
    if (numW >= 22.0f) {
        const RectDip hpNumRc = { numX, hpY - 8.0f, numW, 16.0f };
        drawText(rt, utf8ToW(std::to_string(pv.pub.hp) + "/" + std::to_string(pv.pub.maxHp)),
                 hpNumRc, fmtTiny_.get(), dead ? theme::kTextMuted : theme::kTextSecondary);
    }

    // 第 3 行：装备与状态标签（窄卡右下角并排展示手牌数胶囊）
    std::string statusLine;
    if (pv.pub.weapon != kNoCard)  statusLine += "[武]";
    if (pv.pub.armor != kNoCard)   statusLine += "[防]";
    if (pv.pub.mountP1 != kNoCard) statusLine += "[+1]";
    if (pv.pub.mountM1 != kNoCard) statusLine += "[-1]";
    if (pv.pub.delayed != kNoCard) statusLine += "[判]";
    if (pv.pub.flipped)            statusLine += "[翻面]";
    if (pv.pub.wineBuff)           statusLine += "[酒]";
    if (pv.pub.cannotKill)         statusLine += "[禁杀]";
    if (pv.pub.chainedWith.has_value()) statusLine += "[连环]";
    if (dead)                      statusLine = "已阵亡";
    if (statusLine.empty())        statusLine = charDef(pv.pub.character).skill1Name;

    if (narrowCard) {
        const RectDip handBadge = { rc.right() - 32.0f, rc.bottom() - 21.0f, 27.0f, 16.0f };
        fillRoundRect(rt, handBadge, 4.0f, hexColor(0x0D1018, 0.90f));
        drawRoundRect(rt, handBadge, 4.0f, theme::kGoldDim, 0.85f);
        drawText(rt, utf8ToW(std::to_string(pv.pub.handCount) + "牌"), handBadge, fmtTiny_.get(),
                 theme::kGoldBright, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        const RectDip stRc = { infoX, rc.bottom() - 22.0f, std::max(24.0f, infoW - 31.0f), 18.0f };
        drawText(rt, utf8ToW(statusLine), stRc, fmtTiny_.get(),
                 dead ? theme::kCinnabar : theme::kTextSecondary);
    } else {
        const RectDip stRc = { infoX, rc.bottom() - 22.0f, infoW, 18.0f };
        drawText(rt, utf8ToW(statusLine), stRc, fmtTiny_.get(),
                 dead ? theme::kCinnabar : theme::kTextSecondary);
    }
}

void D2DRenderer::drawCenterDeckAndSpotlight(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am) {
    const RectDip& dw = state.layout.deckWidget;
    if (dw.w > 10.0f) {
        fillRoundRect(rt, dw, 15.0f, hexColor(0x14171F, 0.90f));
        drawRoundRect(rt, dw, 15.0f, theme::kGoldDim, 1.0f);
        const std::string deckTxt = "牌堆 " + std::to_string(state.snapshot.drawPileSize) +
                                    "  ·  弃牌 " + std::to_string(state.snapshot.discardPileSize);
        drawText(rt, utf8ToW(deckTxt), dw, fmtSmall_.get(), theme::kGoldBright,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    // 若 5v5 正处于押注阶段，中央下方由押注面板接管
    if (state.mode == MatchMode::TeamBattle && state.bettingPhase) return;

    const RectDip& cs = state.layout.centerStage;
    if (cs.w < 120.0f || cs.h < 100.0f) return;

    // 中央牌背堆 + 最新打出牌面插画展示
    const float cardW = state.layout.compact ? 82.0f : 98.0f;
    const float cardH = cardW * 1.40f;
    const float cy = cs.centerY() + 10.0f;

    // 左侧：牌堆叠影（使用 card_back.png）
    const RectDip backRc = { cs.centerX() - cardW - 10.0f, cy - cardH * 0.5f, cardW, cardH };
    ID2D1Bitmap* backBmp = am.cardBack();
    if (backBmp) {
        rt->DrawBitmap(backBmp, toRectF(backRc), 0.96f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        drawRoundRect(rt, backRc, 6.0f, theme::kGoldPrimary, 1.3f);
    } else {
        fillRoundRect(rt, backRc, 6.0f, theme::kPanelLacquer);
        drawRoundRect(rt, backRc, 6.0f, theme::kGoldPrimary, 1.4f);
        drawText(rt, L"猪国杀", backRc, fmtHeading_.get(), theme::kGoldBright,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    // 右侧：当前出牌焦点的牌面插画（使用 card_kill.png / card_peach.png / 其余卡回退）
    const RectDip frontRc = { cs.centerX() + 10.0f, cy - cardH * 0.5f, cardW, cardH };
    CardId spotCard = kNoCard;
    std::string caption = "等待出牌";
    if (!state.centerCards.empty()) {
        spotCard = state.centerCards.back().cardId;
        caption  = state.centerCards.back().caption;
    } else if (!state.snapshot.pilePreview.empty()) {
        spotCard = state.snapshot.pilePreview.front();
        caption  = std::string(cardName(spotCard));
    }

    const RgbaColor accent = cardAccentColor(spotCard);
    fillRoundRect(rt, frontRc, 7.0f, theme::kPanelLacquer);

    if (spotCard < DECK_SIZE) {
        const RectDip artRc = { frontRc.x + 5.0f, frontRc.y + 22.0f, frontRc.w - 10.0f, frontRc.w - 10.0f };
        ID2D1Bitmap* artBmp = am.cardArtFor(spotCard);
        if (artBmp) {
            rt->DrawBitmap(artBmp, toRectF(artRc), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            drawRoundRect(rt, artRc, 4.0f, theme::kGoldDim, 0.9f);
        } else {
            RgbaColor tint = accent;
            tint.a = 0.20f;
            fillRoundRect(rt, artRc, 4.0f, tint);
            drawRoundRect(rt, artRc, 4.0f, accent, 1.0f);
            drawText(rt, utf8ToW(cardName(spotCard)), artRc, fmtHeading_.get(), theme::kGoldBright,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true);
        }

        const Suit s = cardSuit(spotCard);
        const RgbaColor suitCol = (s == SUIT_HEART || s == SUIT_DIAMOND) ? theme::kCinnabar : theme::kTextPrimary;
        const RectDip suitRc = { frontRc.x + 6.0f, frontRc.y + 3.0f, frontRc.w - 12.0f, 18.0f };
        drawText(rt, utf8ToW(suitSymbolUtf8(s) + " " + cardName(spotCard)), suitRc, fmtSmall_.get(), suitCol);

        const RectDip capRc = { frontRc.x + 4.0f, frontRc.bottom() - 22.0f, frontRc.w - 8.0f, 18.0f };
        drawText(rt, utf8ToW(caption), capRc, fmtTiny_.get(), theme::kTextSecondary,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    } else {
        drawText(rt, L"待机中", frontRc, fmtSmall_.get(), theme::kTextMuted,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    drawRoundRect(rt, frontRc, 7.0f, accent, 1.6f);

    // 终局横幅提示（当模态框关闭时依然在战桌正中清晰标识胜负）
    if (state.snapshot.termination != MatchTermination::Ongoing) {
        const RectDip winBar = { cs.x + 8.0f, frontRc.bottom() + 12.0f, cs.w - 16.0f, 34.0f };
        fillRoundRect(rt, winBar, 8.0f, hexColor(0x14171F, 0.95f));
        drawRoundRect(rt, winBar, 8.0f, theme::kGoldBright, 1.5f);
        drawText(rt, utf8ToW(state.snapshot.resultText), winBar, fmtHeading_.get(), theme::kGoldBright,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

void D2DRenderer::drawAnimatedArcsAndPopups(ID2D1RenderTarget* rt, const AppUiState& state) {
    // 弯曲贝塞尔攻击/技能弧线
    for (const auto& arc : state.arcs) {
        if (arc.from < 1 || arc.from > kMaxPlayers || arc.to < 1 || arc.to > kMaxPlayers) continue;
        const RectDip& rA = state.layout.playerCards[arc.from];
        const RectDip& rB = state.layout.playerCards[arc.to];
        if (rA.w <= 1.0f || rB.w <= 1.0f) continue;

        const float t = static_cast<float>(std::clamp(arc.ageSec / std::max(0.05, arc.lifeSec), 0.0, 1.0));
        const float alpha = 1.0f - t * t;
        RgbaColor col = (arc.type == EventType::Dodge) ? theme::kIndigo
                       : ((arc.type == EventType::Heal) ? theme::kJade
                       : (arc.isFriendlySplash ? theme::kAmber : theme::kCinnabar));
        col.a = alpha;

        const D2D1_POINT_2F p0 = D2D1::Point2F(rA.centerX(), rA.centerY());
        const D2D1_POINT_2F p2 = D2D1::Point2F(rB.centerX(), rB.centerY());
        const float mx = (p0.x + p2.x) * 0.5f;
        const float my = (p0.y + p2.y) * 0.5f;
        // 控制点向战桌中心微微拱起形成优雅弧线
        const D2D1_POINT_2F ctrl = D2D1::Point2F(
            mx * 0.78f + state.layout.arenaRect.centerX() * 0.22f,
            my * 0.78f + state.layout.arenaRect.centerY() * 0.22f - 24.0f);

        ComPtr<ID2D1PathGeometry> geo;
        if (SUCCEEDED(d2dFactory_->CreatePathGeometry(geo.put()))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(geo->Open(sink.put()))) {
                sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(ctrl, p2));
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->Close();
                setBrush(rt, col);
                rt->DrawGeometry(geo.get(), sharedBrush_.get(), 2.6f);
            }
        }
        // 目标冲击光点
        setBrush(rt, col);
        rt->FillEllipse(D2D1::Ellipse(p2, 5.5f * (1.0f - t * 0.4f), 5.5f * (1.0f - t * 0.4f)), sharedBrush_.get());
    }

    // 浮动伤害/回复/技能飘字
    for (const auto& pop : state.popups) {
        if (pop.target < 1 || pop.target > kMaxPlayers) continue;
        const RectDip& card = state.layout.playerCards[pop.target];
        if (card.w <= 1.0f) continue;

        const float t = static_cast<float>(std::clamp(pop.ageSec / std::max(0.05, pop.lifeSec), 0.0, 1.0));
        const float rise = t * 28.0f;
        RgbaColor col = pop.isHeal ? theme::kJade : (pop.isSkill ? theme::kPlum : theme::kCinnabar);
        col.a = 1.0f - t * 0.85f;

        const RectDip pill = { card.centerX() - 44.0f, card.y - 10.0f - rise, 88.0f, 22.0f };
        RgbaColor bg = theme::kBgObsidian;
        bg.a = 0.80f * col.a;
        fillRoundRect(rt, pill, 11.0f, bg);
        drawRoundRect(rt, pill, 11.0f, col, 1.2f);
        drawText(rt, utf8ToW(pop.text), pill, fmtSmall_.get(), col,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

} // namespace pig::ui
