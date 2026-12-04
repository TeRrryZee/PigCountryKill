#pragma once

// Manifest 资源 ID (RT_MANIFEST = 24)
#define IDR_APP_MANIFEST       1

// RCDATA 内嵌美术资源 ID（外置 assets/ 优先，缺失时回退此 RCDATA，仍缺失时回退 Direct2D 矢量）
#define IDR_UI_TABLE_BG        101
#define IDR_UI_CARD_BACK       102

// 13 位猪将头像 (CHAR_NONE=0 .. CHAR_DAGONG=12)
#define IDR_AVATAR_NONE        200
#define IDR_AVATAR_CUIPI       201
#define IDR_AVATAR_TIANYU      202
#define IDR_AVATAR_QIMO        203
#define IDR_AVATAR_DAOYUAN     204
#define IDR_AVATAR_YUQIU       205
#define IDR_AVATAR_QINGZHONG   206
#define IDR_AVATAR_JIAHAO      207
#define IDR_AVATAR_JIAXIN      208
#define IDR_AVATAR_KUNKUN      209
#define IDR_AVATAR_EE          210
#define IDR_AVATAR_ZAOBA       211
#define IDR_AVATAR_DAGONG      212

// 12 类核心牌面插画
#define IDR_CARD_KILL          301
#define IDR_CARD_DODGE         302
#define IDR_CARD_PEACH         303
#define IDR_CARD_WINE          304
#define IDR_CARD_DUEL          305
#define IDR_CARD_NANMAN        306
#define IDR_CARD_WANJIAN       307
#define IDR_CARD_WUXIE         308
#define IDR_CARD_DISMANTLE     309
#define IDR_CARD_STEAL         310
#define IDR_CARD_EQUIP         311
#define IDR_CARD_DELAYED       312
