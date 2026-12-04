#pragma once
#include <array>
#include <cstdint>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>

#include "core/cards.h"
#include "core/characters.h"

namespace pig::ui {

// 轻量级零外部依赖 COM RAII 智能指针（MinGW64 与 MSVC 均零告警、零泄漏）
template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ~ComPtr() { reset(); }

    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    ComPtr(ComPtr&& o) noexcept : ptr_(o.ptr_) { o.ptr_ = nullptr; }
    ComPtr& operator=(ComPtr&& o) noexcept {
        if (this != &o) {
            reset();
            ptr_ = o.ptr_;
            o.ptr_ = nullptr;
        }
        return *this;
    }

    T*  get() const { return ptr_; }
    T*  operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }

    T** put() {
        reset();
        return &ptr_;
    }

    void reset(T* p = nullptr) {
        if (ptr_) ptr_->Release();
        ptr_ = p;
    }

private:
    T* ptr_ = nullptr;
};

enum class AssetLoadSource : uint8_t {
    VectorFallback   = 0,
    EmbeddedResource = 1,
    ExternalFile     = 2
};

enum class CardArtKind : uint8_t {
    Kill = 0,
    Dodge,
    Peach,
    Wine,
    Duel,
    Nanman,
    Wanjian,
    Wuxie,
    Dismantle,
    Steal,
    Equip,
    Delayed,
    Count
};

struct LoadedBitmapSlot {
    ComPtr<ID2D1Bitmap> bitmap;
    AssetLoadSource     source = AssetLoadSource::VectorFallback;
    uint32_t            width  = 0;
    uint32_t            height = 0;
};

struct AssetSummary {
    int totalSlots    = 0;
    int externalCount = 0;
    int embeddedCount = 0;
    int fallbackCount = 0;
};

// 资源加载优先级：外置 assets/ 文件 > 内嵌 .rc RCDATA > Direct2D 矢量回退；支持 F5 热重载
class AssetManager {
public:
    AssetManager();
    ~AssetManager();

    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    bool initializeWic();
    void shutdown();

    void setExternalRoot(const std::string& assetsDir);
    const std::string& externalRoot() const { return externalRoot_; }

    // 绑定/重载全部设备相关 ID2D1Bitmap（设备丢失重绘或按 F5 热重载调用）
    void reloadAll(ID2D1RenderTarget* rt);
    void releaseDeviceResources();

    ID2D1Bitmap* tableBg() const { return tableBg_.bitmap.get(); }
    ID2D1Bitmap* cardBack() const { return cardBack_.bitmap.get(); }
    ID2D1Bitmap* avatarFor(PigCharacter ch) const;
    ID2D1Bitmap* cardArtFor(CardId cardId) const;
    ID2D1Bitmap* cardArtByKind(CardArtKind kind) const;

    AssetLoadSource tableBgSource() const { return tableBg_.source; }
    AssetLoadSource avatarSource(PigCharacter ch) const;
    AssetSummary    summary() const;

    IWICImagingFactory* wicFactory() const { return wicFactory_.get(); }

    static CardArtKind cardArtKindForCard(CardId cardId);
    static bool saveWicBitmapToPng(IWICImagingFactory* factory, IWICBitmap* bitmap, const std::string& outPath);

private:
    bool loadBitmapFromFile(ID2D1RenderTarget* rt, const std::wstring& path, LoadedBitmapSlot& out);
    bool loadBitmapFromResource(ID2D1RenderTarget* rt, int resourceId, LoadedBitmapSlot& out);
    bool decodeWicDecoderToD2D(ID2D1RenderTarget* rt, IWICBitmapDecoder* decoder, LoadedBitmapSlot& out);
    void loadSlot(ID2D1RenderTarget* rt, const std::string& relPath, int resourceId, LoadedBitmapSlot& out);

    ComPtr<IWICImagingFactory> wicFactory_;
    std::string                externalRoot_;

    LoadedBitmapSlot                                                tableBg_;
    LoadedBitmapSlot                                                cardBack_;
    std::array<LoadedBitmapSlot, CHAR_COUNT>                        avatars_;
    std::array<LoadedBitmapSlot, static_cast<size_t>(CardArtKind::Count)> cardArts_;
};

} // namespace pig::ui
