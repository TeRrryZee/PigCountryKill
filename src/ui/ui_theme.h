#pragma once
#include <cstdint>

namespace pig::ui {

struct RgbaColor {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

constexpr RgbaColor hexColor(uint32_t rgb, float alpha = 1.0f) {
    return RgbaColor{
        static_cast<float>((rgb >> 16) & 0xFFU) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFFU) / 255.0f,
        static_cast<float>(rgb & 0xFFU) / 255.0f,
        alpha
    };
}

// ==================== 国风墨金 · 三国杀潮牌战桌 色板 ====================
namespace theme {

// 玄漆底色与层级表面
constexpr RgbaColor kBgObsidian    = hexColor(0x0C0E14, 1.00f); // 主底漆
constexpr RgbaColor kPanelLacquer  = hexColor(0x14171F, 0.94f); // 墨玉面板
constexpr RgbaColor kSurfaceCard   = hexColor(0x1B202C, 0.96f); // 牌桌卡片面
constexpr RgbaColor kSurfaceHover  = hexColor(0x242B3B, 0.98f); // 悬浮高亮面
constexpr RgbaColor kModalScrim    = hexColor(0x06070B, 0.78f); // 模态遮罩

// 描金线与边框
constexpr RgbaColor kGoldPrimary   = hexColor(0xD4AF6A, 1.00f); // 古金主线
constexpr RgbaColor kGoldBright    = hexColor(0xF2D28B, 1.00f); // 鎏金高亮
constexpr RgbaColor kGoldDim       = hexColor(0x5E4E31, 0.85f); // 暗金分割线
constexpr RgbaColor kBorderSubtle  = hexColor(0x2B3242, 1.00f); // 墨灰细框

// 宣纸暖白文字层级
constexpr RgbaColor kTextPrimary   = hexColor(0xF4EFE6, 1.00f); // 宣白主字
constexpr RgbaColor kTextSecondary = hexColor(0xBFB6A6, 1.00f); // 暖灰次字
constexpr RgbaColor kTextMuted     = hexColor(0x7E786D, 1.00f); // 淡墨辅字

// 语义功能色
constexpr RgbaColor kCinnabar      = hexColor(0xD9434E, 1.00f); // 朱砂红（红队/主猪/杀/伤害）
constexpr RgbaColor kCinnabarSoft  = hexColor(0xD9434E, 0.22f);
constexpr RgbaColor kJade          = hexColor(0x22B585, 1.00f); // 翡翠绿（忠猪/回复/桃/盈利）
constexpr RgbaColor kJadeSoft      = hexColor(0x22B585, 0.22f);
constexpr RgbaColor kIndigo        = hexColor(0x3B82C4, 1.00f); // 靛青蓝（蓝队/反猪/闪）
constexpr RgbaColor kIndigoSoft    = hexColor(0x3B82C4, 0.22f);
constexpr RgbaColor kAmber         = hexColor(0xE5A93B, 1.00f); // 琥珀金（内奸/猪猪币/赔率）
constexpr RgbaColor kAmberSoft     = hexColor(0xE5A93B, 0.20f);
constexpr RgbaColor kPlum          = hexColor(0x8B5CF6, 1.00f); // 紫檀（锦囊/技能触发）
constexpr RgbaColor kPlumSoft      = hexColor(0x8B5CF6, 0.22f);
constexpr RgbaColor kDeadTint      = hexColor(0x11131A, 0.75f); // 阵亡灰暗遮罩

} // namespace theme

} // namespace pig::ui
