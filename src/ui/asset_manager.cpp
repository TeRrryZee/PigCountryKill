#include "ui/asset_manager.h"

#include <filesystem>

#include "core/logger.h"
#include "resource_ids.h"

namespace pig::ui {

namespace {

std::wstring utf8ToWideUi(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

std::string wideToUtf8Ui(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

std::string detectDefaultAssetsRoot() {
    wchar_t exeBuf[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    std::error_code ec;
    if (len > 0 && len < MAX_PATH) {
        const std::filesystem::path exeDir = std::filesystem::path(exeBuf).parent_path();
        const std::filesystem::path nearAssets = exeDir / "assets";
        if (std::filesystem::exists(nearAssets, ec)) {
            return wideToUtf8Ui(nearAssets.wstring());
        }
        // 开发构建目录 (build/<preset>/) 回溯两层查找项目根目录 assets/
        const std::filesystem::path repoAssets = exeDir.parent_path().parent_path() / "assets";
        if (std::filesystem::exists(repoAssets, ec)) {
            return wideToUtf8Ui(repoAssets.wstring());
        }
    }
    const std::filesystem::path cwdAssets = std::filesystem::current_path(ec) / "assets";
    if (std::filesystem::exists(cwdAssets, ec)) {
        return wideToUtf8Ui(cwdAssets.wstring());
    }
    return "assets";
}

constexpr std::array<int, CHAR_COUNT> kAvatarResourceIds = {
    IDR_AVATAR_NONE,      IDR_AVATAR_CUIPI,    IDR_AVATAR_TIANYU,
    IDR_AVATAR_QIMO,      IDR_AVATAR_DAOYUAN,  IDR_AVATAR_YUQIU,
    IDR_AVATAR_QINGZHONG, IDR_AVATAR_JIAHAO,   IDR_AVATAR_JIAXIN,
    IDR_AVATAR_KUNKUN,    IDR_AVATAR_EE,       IDR_AVATAR_ZAOBA,
    IDR_AVATAR_DAGONG
};

struct CardArtSpec {
    const char* relPath;
    int         resourceId;
};

constexpr std::array<CardArtSpec, static_cast<size_t>(CardArtKind::Count)> kCardArtSpecs = {{
    { "cards/card_kill.png",      IDR_CARD_KILL },
    { "cards/card_dodge.png",     IDR_CARD_DODGE },
    { "cards/card_peach.png",     IDR_CARD_PEACH },
    { "cards/card_wine.png",      IDR_CARD_WINE },
    { "cards/card_duel.png",      IDR_CARD_DUEL },
    { "cards/card_nanman.png",    IDR_CARD_NANMAN },
    { "cards/card_wanjian.png",   IDR_CARD_WANJIAN },
    { "cards/card_wuxie.png",     IDR_CARD_WUXIE },
    { "cards/card_dismantle.png", IDR_CARD_DISMANTLE },
    { "cards/card_steal.png",     IDR_CARD_STEAL },
    { "cards/card_equip.png",     IDR_CARD_EQUIP },
    { "cards/card_delayed.png",   IDR_CARD_DELAYED }
}};

} // namespace

AssetManager::AssetManager() {
    externalRoot_ = detectDefaultAssetsRoot();
}

AssetManager::~AssetManager() {
    shutdown();
}

bool AssetManager::initializeWic() {
    if (wicFactory_) return true;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(wicFactory_.put()));
    if (FAILED(hr)) {
        Logger::instance().log(LogLevel::Error, "Asset", "CoCreateInstance(WICImagingFactory) failed");
        return false;
    }
    return true;
}

void AssetManager::shutdown() {
    releaseDeviceResources();
    wicFactory_.reset();
}

void AssetManager::setExternalRoot(const std::string& assetsDir) {
    externalRoot_ = assetsDir;
}

void AssetManager::releaseDeviceResources() {
    tableBg_.bitmap.reset();
    tableBg_.source = AssetLoadSource::VectorFallback;
    cardBack_.bitmap.reset();
    cardBack_.source = AssetLoadSource::VectorFallback;
    for (auto& s : avatars_) {
        s.bitmap.reset();
        s.source = AssetLoadSource::VectorFallback;
    }
    for (auto& s : cardArts_) {
        s.bitmap.reset();
        s.source = AssetLoadSource::VectorFallback;
    }
}

bool AssetManager::decodeWicDecoderToD2D(ID2D1RenderTarget* rt, IWICBitmapDecoder* decoder, LoadedBitmapSlot& out) {
    if (!rt || !decoder || !wicFactory_) return false;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.put()))) return false;

    UINT w = 0, h = 0;
    frame->GetSize(&w, &h);

    ComPtr<IWICFormatConverter> converter;
    if (FAILED(wicFactory_->CreateFormatConverter(converter.put()))) return false;
    if (FAILED(converter->Initialize(
            frame.get(),
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeMedianCut))) {
        return false;
    }

    if (FAILED(rt->CreateBitmapFromWicBitmap(converter.get(), nullptr, out.bitmap.put()))) {
        return false;
    }
    out.width  = w;
    out.height = h;
    return true;
}

bool AssetManager::loadBitmapFromFile(ID2D1RenderTarget* rt, const std::wstring& path, LoadedBitmapSlot& out) {
    if (!wicFactory_ || !rt) return false;
    ComPtr<IWICBitmapDecoder> decoder;
    HRESULT hr = wicFactory_->CreateDecoderFromFilename(
        path.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,
        decoder.put());
    if (FAILED(hr)) return false;

    if (!decodeWicDecoderToD2D(rt, decoder.get(), out)) return false;
    out.source = AssetLoadSource::ExternalFile;
    return true;
}

bool AssetManager::loadBitmapFromResource(ID2D1RenderTarget* rt, int resourceId, LoadedBitmapSlot& out) {
    if (!wicFactory_ || !rt || resourceId <= 0) return false;
    HMODULE hMod = GetModuleHandleW(nullptr);
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!hRes) return false;

    HGLOBAL hMem = LoadResource(hMod, hRes);
    if (!hMem) return false;
    void* ptr = LockResource(hMem);
    const DWORD size = SizeofResource(hMod, hRes);
    if (!ptr || size == 0) return false;

    ComPtr<IWICStream> stream;
    if (FAILED(wicFactory_->CreateStream(stream.put()))) return false;
    if (FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(ptr), size))) return false;

    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wicFactory_->CreateDecoderFromStream(
            stream.get(), nullptr, WICDecodeMetadataCacheOnLoad, decoder.put()))) {
        return false;
    }

    if (!decodeWicDecoderToD2D(rt, decoder.get(), out)) return false;
    out.source = AssetLoadSource::EmbeddedResource;
    return true;
}

void AssetManager::loadSlot(ID2D1RenderTarget* rt, const std::string& relPath, int resourceId, LoadedBitmapSlot& out) {
    out.bitmap.reset();
    out.source = AssetLoadSource::VectorFallback;
    out.width  = 0;
    out.height = 0;

    if (!rt || !wicFactory_) return;

    // 1. 优先尝试外置 assets/ 覆盖目录（支持策划/美术按 F5 实时热重载）
    if (!externalRoot_.empty()) {
        std::error_code ec;
        const std::filesystem::path full = std::filesystem::u8path(externalRoot_) / std::filesystem::u8path(relPath);
        if (std::filesystem::exists(full, ec) && loadBitmapFromFile(rt, full.wstring(), out)) {
            return;
        }
    }

    // 2. 回退到 .rc 内嵌 RCDATA 资源（支持单 .exe 脱机零外部文件运行）
    if (loadBitmapFromResource(rt, resourceId, out)) {
        return;
    }

    // 3. 均不存在时保持 VectorFallback，由 D2DRenderer 绘制精致国风墨金矢量兜底
    out.source = AssetLoadSource::VectorFallback;
}

void AssetManager::reloadAll(ID2D1RenderTarget* rt) {
    releaseDeviceResources();
    if (!rt) return;
    if (!initializeWic()) return;

    loadSlot(rt, "ui/table_bg.png",  IDR_UI_TABLE_BG,  tableBg_);
    loadSlot(rt, "ui/card_back.png", IDR_UI_CARD_BACK, cardBack_);

    for (size_t i = 0; i < CHAR_COUNT; ++i) {
        const auto ch = static_cast<PigCharacter>(i);
        const std::string rel = std::string("avatars/") + charAssetKey(ch) + ".png";
        loadSlot(rt, rel, kAvatarResourceIds[i], avatars_[i]);
    }

    for (size_t i = 0; i < kCardArtSpecs.size(); ++i) {
        loadSlot(rt, kCardArtSpecs[i].relPath, kCardArtSpecs[i].resourceId, cardArts_[i]);
    }

    const AssetSummary s = summary();
    Logger::instance().log(LogLevel::Info, "Asset",
                           "Reloaded assets: external=" + std::to_string(s.externalCount) +
                           " embedded=" + std::to_string(s.embeddedCount) +
                           " fallback=" + std::to_string(s.fallbackCount));
}

ID2D1Bitmap* AssetManager::avatarFor(PigCharacter ch) const {
    const size_t idx = static_cast<size_t>(ch);
    return (idx < CHAR_COUNT) ? avatars_[idx].bitmap.get() : nullptr;
}

AssetLoadSource AssetManager::avatarSource(PigCharacter ch) const {
    const size_t idx = static_cast<size_t>(ch);
    return (idx < CHAR_COUNT) ? avatars_[idx].source : AssetLoadSource::VectorFallback;
}

CardArtKind AssetManager::cardArtKindForCard(CardId cardId) {
    if (cardId >= DECK_SIZE) return CardArtKind::Kill;
    const char t = cardType(cardId);
    switch (t) {
        case 'K':
        case 'h':
        case 'l': return CardArtKind::Kill;
        case 'D': return CardArtKind::Dodge;
        case 'P': return CardArtKind::Peach;
        case 'A': return CardArtKind::Wine;
        case 'F': return CardArtKind::Duel;
        case 'N': return CardArtKind::Nanman;
        case 'W': return CardArtKind::Wanjian;
        case 'J': return CardArtKind::Wuxie;
        case 'C': return CardArtKind::Dismantle;
        case 'S': return CardArtKind::Steal;
        case 'Z':
        case 'E':
        case 'M':
        case 'm': return CardArtKind::Equip;
        case 'L':
        case 'B':
        case 'I': return CardArtKind::Delayed;
        default:  return CardArtKind::Duel;
    }
}

ID2D1Bitmap* AssetManager::cardArtByKind(CardArtKind kind) const {
    const size_t idx = static_cast<size_t>(kind);
    return (idx < cardArts_.size()) ? cardArts_[idx].bitmap.get() : nullptr;
}

ID2D1Bitmap* AssetManager::cardArtFor(CardId cardId) const {
    return cardArtByKind(cardArtKindForCard(cardId));
}

AssetSummary AssetManager::summary() const {
    AssetSummary s{};
    auto count = [&s](const LoadedBitmapSlot& slot) {
        ++s.totalSlots;
        if (slot.source == AssetLoadSource::ExternalFile) ++s.externalCount;
        else if (slot.source == AssetLoadSource::EmbeddedResource) ++s.embeddedCount;
        else ++s.fallbackCount;
    };
    count(tableBg_);
    count(cardBack_);
    for (const auto& a : avatars_) count(a);
    for (const auto& c : cardArts_) count(c);
    return s;
}

bool AssetManager::saveWicBitmapToPng(IWICImagingFactory* factory, IWICBitmap* bitmap, const std::string& outPath) {
    if (!factory || !bitmap || outPath.empty()) return false;
    const std::wstring wpath = utf8ToWideUi(outPath);

    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(stream.put()))) return false;
    if (FAILED(stream->InitializeFromFilename(wpath.c_str(), GENERIC_WRITE))) return false;

    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()))) return false;
    if (FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache))) return false;

    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(encoder->CreateNewFrame(frame.put(), nullptr))) return false;
    if (FAILED(frame->Initialize(nullptr))) return false;

    UINT w = 0, h = 0;
    bitmap->GetSize(&w, &h);
    if (FAILED(frame->SetSize(w, h))) return false;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&fmt))) return false;
    if (FAILED(frame->WriteSource(bitmap, nullptr))) return false;
    if (FAILED(frame->Commit())) return false;
    if (FAILED(encoder->Commit())) return false;
    return true;
}

} // namespace pig::ui
