#pragma once
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// ====================================================================
//  猪国杀 — 完整卡牌定义 (162张，自定义牌组 from 牌组.txt)
// ====================================================================
//  花色: H=红桃 S=黑桃 D=方块 C=梅花
//  点数: 1-13 (A=1, J=11, Q=12, K=13)
//  卡牌ID: 0-161 (按牌组.txt顺序)
// ====================================================================

// ---- 花色 ----
enum Suit : char { SUIT_HEART = 0, SUIT_SPADE = 1, SUIT_DIAMOND = 2, SUIT_CLUB = 3 };
inline const wchar_t* suitSymbol(Suit s) {
    switch (s) {
        case SUIT_HEART:   return L"♥";
        case SUIT_SPADE:   return L"♠";
        case SUIT_DIAMOND: return L"♦";
        case SUIT_CLUB:    return L"♣";
    }
    return L"";
}
inline const char* suitName(Suit s) {
    switch (s) {
        case SUIT_HEART:   return "红桃";
        case SUIT_SPADE:   return "黑桃";
        case SUIT_DIAMOND: return "方块";
        case SUIT_CLUB:    return "梅花";
    }
    return "";
}

// ---- 卡牌类型码 ----
//  K=杀 D=闪 P=桃 F=决斗 N=南蛮入侵 W=万箭齐发 J=无懈可击
//  G=过河拆桥 S=顺手牵羊 C=无中生有 H=五谷丰登 Y=桃园结义 B=借刀杀人
//  L=乐不思蜀 T=闪电 E=装备(武器/防具/坐骑)
//  Z=酒 R=火攻 V=铁索连环 U=兵粮寸断

// ---- 卡牌定义 ----
struct CardColor { unsigned char r, g, b; };

struct CardDef {
    Suit         suit;
    char         rank;       // 1-13
    char         type;       // 类型码
    const char*  name;       // 中文名
    const char*  desc;       // 简短描述
    int          range;      // 武器攻击范围(0=非武器)
    int          mountDist;  // 坐骑距离修正(+1/-1/0)
    bool         isFire;     // 火属性 (火杀/火攻)
    bool         isThunder;  // 雷属性 (雷杀)
    bool         isBlack;    // 黑色 (for 仁王盾)
};

// ---- 经典104张牌组 (保留兼容) ----
const CardDef CARD_DEFS_CLASSIC[] = {
    // ============ 第一套 (0-51) ============
    { SUIT_HEART,   1, 'Y', "桃园结义",   "全体回1体力", 0, 0, false, false, false },
    { SUIT_HEART,   2, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_HEART,   3, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_HEART,   4, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_HEART,   5, 'E', "麒麟弓",     "武器[5]杀中可拆坐骑", 5, 0, false, false, false },
    { SUIT_HEART,   6, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_HEART,   7, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_HEART,   8, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_HEART,   9, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_HEART,  10, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_HEART,  11, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_HEART,  12, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_HEART,  13, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_SPADE,   1, 'F', "决斗",       "互出杀拼点", 0, 0, false, false, false },
    { SUIT_SPADE,   2, 'E', "雌雄双股剑", "武器[2]异性出杀对方弃牌或你摸牌", 2, 0, false, false, false },
    { SUIT_SPADE,   3, 'G', "过河拆桥",   "拆对方1张牌", 0, 0, false, false, false },
    { SUIT_SPADE,   4, 'G', "过河拆桥",   "拆对方1张牌", 0, 0, false, false, false },
    { SUIT_SPADE,   5, 'E', "青龙偃月刀", "武器[3]杀被闪可追刀", 3, 0, false, false, false },
    { SUIT_SPADE,   6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0, 0, false, false, false },
    { SUIT_SPADE,   7, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_SPADE,   8, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_SPADE,   9, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_SPADE,  10, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_SPADE,  11, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0, false, false, false },
    { SUIT_SPADE,  12, 'G', "过河拆桥",   "拆对方1张牌", 0, 0, false, false, false },
    { SUIT_SPADE,  13, 'N', "南蛮入侵",   "群体:所有人出杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1, 0, false, false, false },
    { SUIT_DIAMOND, 2, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 3, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 4, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 5, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 6, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_DIAMOND, 7, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_DIAMOND, 8, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_DIAMOND, 9, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_DIAMOND,10, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_DIAMOND,11, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND,12, 'P', "桃",         "回1体力/救濒死", 0, 0, false, false, false },
    { SUIT_DIAMOND,13, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    1, 'F', "决斗",       "互出杀拼点", 0, 0, false, false, false },
    { SUIT_CLUB,    2, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    3, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    4, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    5, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    6, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    7, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    8, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    9, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,   10, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,   11, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,   12, 'B', "借刀杀人",   "让装备武器者攻击目标", 0, 0, false, false, false },
    { SUIT_CLUB,   13, 'B', "借刀杀人",   "让装备武器者攻击目标", 0, 0, false, false, false },
    // ============ 第二套 (52-103) ============
    { SUIT_HEART,   1, 'W', "万箭齐发",   "群体:所有人出闪", 0, 0, false, false, false },
    { SUIT_HEART,   2, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_HEART,   3, 'H', "五谷丰登",   "亮出N张牌依次选走", 0, 0, false, false, false },
    { SUIT_HEART,   4, 'H', "五谷丰登",   "亮出N张牌依次选走", 0, 0, false, false, false },
    { SUIT_HEART,   5, 'E', "赤兔",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_HEART,   6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0, 0, false, false, false },
    { SUIT_HEART,   7, 'C', "无中生有",   "摸2张牌", 0, 0, false, false, false },
    { SUIT_HEART,   8, 'C', "无中生有",   "摸2张牌", 0, 0, false, false, false },
    { SUIT_HEART,   9, 'C', "无中生有",   "摸2张牌", 0, 0, false, false, false },
    { SUIT_HEART,  10, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_HEART,  11, 'C', "无中生有",   "摸2张牌", 0, 0, false, false, false },
    { SUIT_HEART,  12, 'G', "过河拆桥",   "拆对方1张牌", 0, 0, false, false, false },
    { SUIT_HEART,  13, 'E', "爪黄飞电",   "+1坐骑", 0, 1, false, false, false },
    { SUIT_SPADE,   1, 'T', "闪电",       "延时:判定黑桃2-9受3伤害", 0, 0, false, false, false },
    { SUIT_SPADE,   2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0, 0, false, false, false },
    { SUIT_SPADE,   3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0, false, false, false },
    { SUIT_SPADE,   4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0, false, false, false },
    { SUIT_SPADE,   5, 'E', "绝影",       "+1坐骑", 0, 1, false, false, false },
    { SUIT_SPADE,   6, 'E', "青釭剑",     "武器[2]无视防具", 2, 0, false, false, false },
    { SUIT_SPADE,   7, 'N', "南蛮入侵",   "群体:所有人出杀", 0, 0, false, false, false },
    { SUIT_SPADE,   8, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_SPADE,   9, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_SPADE,  10, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_SPADE,  11, 'J', "无懈可击",   "抵消锦囊效果", 0, 0, false, false, false },
    { SUIT_SPADE,  12, 'E', "丈八蛇矛",   "武器[3]2张牌当杀", 3, 0, false, false, false },
    { SUIT_SPADE,  13, 'E', "大宛",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_DIAMOND, 1, 'F', "决斗",       "互出杀拼点", 0, 0, false, false, false },
    { SUIT_DIAMOND, 2, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0, false, false, false },
    { SUIT_DIAMOND, 4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0, false, false, false },
    { SUIT_DIAMOND, 5, 'E', "贯石斧",     "武器[3]杀被闪可弃2强伤", 3, 0, false, false, false },
    { SUIT_DIAMOND, 6, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 7, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 8, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND, 9, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND,10, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND,11, 'D', "闪",         "躲避杀", 0, 0, false, false, false },
    { SUIT_DIAMOND,12, 'E', "方天画戟",   "武器[4]最后手牌杀可打3目标", 4, 0, false, false, false },
    { SUIT_DIAMOND,13, 'E', "紫骍",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_CLUB,    1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1, 0, false, false, false },
    { SUIT_CLUB,    2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0, 0, false, false, false },
    { SUIT_CLUB,    3, 'G', "过河拆桥",   "拆对方1张牌", 0, 0, false, false, false },
    { SUIT_CLUB,    4, 'G', "过河拆桥",   "拆对方1张牌", 0, 0, false, false, false },
    { SUIT_CLUB,    5, 'E', "的卢",       "+1坐骑", 0, 1, false, false, false },
    { SUIT_CLUB,    6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0, 0, false, false, false },
    { SUIT_CLUB,    7, 'N', "南蛮入侵",   "群体:所有人出杀", 0, 0, false, false, false },
    { SUIT_CLUB,    8, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,    9, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,   10, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,   11, 'K', "杀",         "基础攻击", 0, 0, false, false, false },
    { SUIT_CLUB,   12, 'J', "无懈可击",   "抵消锦囊效果", 0, 0, false, false, false },
    { SUIT_CLUB,   13, 'J', "无懈可击",   "抵消锦囊效果", 0, 0, false, false, false },
};
constexpr int DECK_SIZE_CLASSIC = 104;

// ---- 自定义162张牌组 (from 牌组.txt) ----
const CardDef CARD_DEFS[] = {
    // ============ 点数A (1) ============
    { SUIT_HEART,    1, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_HEART,    1, 'W', "万箭齐发",   "群体:所有人出闪", 0,  0, false, false, false },
    { SUIT_HEART,    1, 'Y', "桃园结义",   "全体回1体力", 0,  0, false, false, false },
    { SUIT_DIAMOND,  1, 'F', "决斗",       "互出杀拼点", 0,  0, false, false, false },
    { SUIT_DIAMOND,  1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1,  0, false, false, false },
    { SUIT_DIAMOND,  1, 'E', "朱雀羽扇",   "武器[4]火杀不可闪避", 4,  0, false, false, false },
    { SUIT_SPADE,    1, 'F', "决斗",       "互出杀拼点", 0,  0, false, false, false },
    { SUIT_SPADE,    1, 'T', "闪电",       "延时:判定黑桃2-9受3伤害", 0,  0, false, false, false },
    { SUIT_SPADE,    1, 'E', "古锭刀",     "武器[2]目标空手牌伤害+1", 2,  0, false, false, false },
    { SUIT_CLUB,     1, 'F', "决斗",       "互出杀拼点", 0,  0, false, false, false },
    { SUIT_CLUB,     1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1,  0, false, false, false },
    { SUIT_CLUB,     1, 'E', "白银狮子",   "防具:装备时回1体力", 0,  0, false, false, false },

    // ============ 点数2 ============
    { SUIT_HEART,    2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    2, 'R', "火攻",       "目标展示手牌弃同花色", 0,  0, true, false, false },
    { SUIT_DIAMOND,  2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  2, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_SPADE,    2, 'E', "雌雄双股剑", "武器[2]异性出杀对方弃牌或你摸牌", 2,  0, false, false, false },
    { SUIT_SPADE,    2, 'E', "寒冰剑",     "武器[2]弃2牌防闪", 2,  0, false, false, false },
    { SUIT_SPADE,    2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0,  0, false, false, false },
    { SUIT_SPADE,    2, 'E', "藤甲",       "防具:普通杀免伤火杀+1伤", 0,  0, false, false, false },
    { SUIT_CLUB,     2, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0,  0, false, false, false },
    { SUIT_CLUB,     2, 'E', "仁王盾",     "防具:黑色杀无效", 0,  0, false, false, false },
    { SUIT_CLUB,     2, 'E', "藤甲",       "防具:普通杀免伤火杀+1伤", 0,  0, false, false, false },

    // ============ 点数3 ============
    { SUIT_HEART,    3, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    3, 'R', "火攻",       "目标展示手牌弃同花色", 0,  0, true, false, false },
    { SUIT_HEART,    3, 'H', "五谷丰登",   "亮出N张牌依次选走", 0,  0, false, false, false },
    { SUIT_DIAMOND,  3, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  3, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_DIAMOND,  3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,    3, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, false },
    { SUIT_SPADE,    3, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,    3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, false },
    { SUIT_CLUB,     3, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     3, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, false },
    { SUIT_CLUB,     3, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, false },

    // ============ 点数4 ============
    { SUIT_HEART,    4, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_HEART,    4, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    4, 'H', "五谷丰登",   "亮出N张牌依次选走", 0,  0, false, false, false },
    { SUIT_DIAMOND,  4, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_DIAMOND,  4, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,    4, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_SPADE,    4, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,    4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, false },
    { SUIT_CLUB,     4, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     4, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, false },
    { SUIT_CLUB,     4, 'U', "兵粮寸断",   "延时:判定非梅花跳过摸牌", 0,  0, false, false, false },

    // ============ 点数5 ============
    { SUIT_HEART,    5, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    5, 'E', "麒麟弓",     "武器[5]杀中可拆坐骑", 5,  0, false, false, false },
    { SUIT_HEART,    5, 'E', "赤兔",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_DIAMOND,  5, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_DIAMOND,  5, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  5, 'E', "贯石斧",     "武器[3]杀被闪可弃2强伤", 3,  0, false, false, false },
    { SUIT_DIAMOND,  5, 'E', "木牛流马",   "宝物:+1手牌上限", 0,  0, false, false, false },
    { SUIT_SPADE,    5, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_SPADE,    5, 'E', "青龙偃月刀", "武器[3]杀被闪可追刀", 3,  0, false, false, false },
    { SUIT_SPADE,    5, 'E', "绝影",       "+1坐骑", 0,  1, false, false, false },
    { SUIT_CLUB,     5, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     5, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_CLUB,     5, 'E', "的卢",       "+1坐骑", 0,  1, false, false, false },

    // ============ 点数6 ============
    { SUIT_HEART,    6, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    6, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  6, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  6, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  6, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,    6, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_SPADE,    6, 'E', "青釭剑",     "武器[2]无视防具", 2,  0, false, false, false },
    { SUIT_SPADE,    6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0,  0, false, false, false },
    { SUIT_CLUB,     6, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     6, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_CLUB,     6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0,  0, false, false, false },

    // ============ 点数7 ============
    { SUIT_HEART,    7, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_HEART,    7, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    7, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  7, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  7, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  7, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,    7, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_SPADE,    7, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_SPADE,    7, 'N', "南蛮入侵",   "群体:所有人出杀", 0,  0, false, false, false },
    { SUIT_CLUB,     7, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     7, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_CLUB,     7, 'N', "南蛮入侵",   "群体:所有人出杀", 0,  0, false, false, false },

    // ============ 点数8 ============
    { SUIT_HEART,    8, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    8, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    8, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  8, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  8, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  8, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,    8, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_SPADE,    8, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_SPADE,    8, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },
    { SUIT_CLUB,     8, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     8, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     8, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, false },

    // ============ 点数9 ============
    { SUIT_HEART,    9, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    9, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    9, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, false },
    { SUIT_SPADE,    9, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_SPADE,    9, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_SPADE,    9, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, false },
    { SUIT_CLUB,     9, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     9, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     9, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, false },

    // ============ 点数10 ============
    { SUIT_HEART,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_HEART,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_HEART,   10, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_DIAMOND, 10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND, 10, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND, 10, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_SPADE,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_SPADE,   10, 'U', "兵粮寸断",   "延时:判定非梅花跳过摸牌", 0,  0, false, false, false },
    { SUIT_CLUB,    10, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    10, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    10, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, false },

    // ============ 点数J (11) ============
    { SUIT_HEART,   11, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_HEART,   11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,   11, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND, 11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND, 11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND, 11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,   11, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,   11, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, false },
    { SUIT_SPADE,   11, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_CLUB,    11, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    11, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    11, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, false },

    // ============ 点数Q (12) ============
    { SUIT_HEART,   12, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,   12, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,   12, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, false },
    { SUIT_HEART,   12, 'T', "闪电",       "延时:判定黑桃2-9受3伤害", 0,  0, false, false, false },
    { SUIT_DIAMOND, 12, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_DIAMOND, 12, 'R', "火攻",       "目标展示手牌弃同花色", 0,  0, true, false, false },
    { SUIT_DIAMOND, 12, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_DIAMOND, 12, 'E', "方天画戟",   "武器[4]最后手牌杀可打3目标", 4,  0, false, false, false },
    { SUIT_SPADE,   12, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,   12, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, false },
    { SUIT_SPADE,   12, 'E', "丈八蛇矛",   "武器[3]2张牌当杀", 3,  0, false, false, false },
    { SUIT_CLUB,    12, 'B', "借刀杀人",   "让装备武器者攻击目标", 0,  0, false, false, false },
    { SUIT_CLUB,    12, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, false },
    { SUIT_CLUB,    12, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },

    // ============ 点数K (13) ============
    { SUIT_HEART,   13, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,   13, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_HEART,   13, 'E', "爪黄飞电",   "+1坐骑", 0,  1, false, false, false },
    { SUIT_DIAMOND, 13, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND, 13, 'E', "紫骍",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_DIAMOND, 13, 'E', "骅骝",       "+1坐骑", 0,  1, false, false, false },
    { SUIT_SPADE,   13, 'N', "南蛮入侵",   "群体:所有人出杀", 0,  0, false, false, false },
    { SUIT_SPADE,   13, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_SPADE,   13, 'E', "大宛",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_CLUB,    13, 'B', "借刀杀人",   "让装备武器者攻击目标", 0,  0, false, false, false },
    { SUIT_CLUB,    13, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, false },
    { SUIT_CLUB,    13, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
};

constexpr int DECK_SIZE = 162;

// ---- 辅助函数 ----
inline const CardDef& cardDef(unsigned char id) { return CARD_DEFS[id]; }
inline char cardType(unsigned char id)           { return CARD_DEFS[id].type; }
inline const char* cardName(unsigned char id)    { return CARD_DEFS[id].name; }
inline Suit cardSuit(unsigned char id)           { return CARD_DEFS[id].suit; }
inline int  cardRank(unsigned char id)           { return CARD_DEFS[id].rank; }
inline bool cardIsFire(unsigned char id)         { return CARD_DEFS[id].isFire; }
inline bool cardIsThunder(unsigned char id)      { return CARD_DEFS[id].isThunder; }
inline bool cardIsBlack(unsigned char id)        { return CARD_DEFS[id].isBlack; }

inline const wchar_t* cardShortWchar(unsigned char id) {
    // 返回卡牌短名(用于迷你牌面)
    switch (cardType(id)) {
        case 'K': {
            if (cardIsFire(id)) return L"火杀";
            if (cardIsThunder(id)) return L"雷杀";
            return L"杀";
        }
        case 'D': return L"闪";
        case 'P': return L"桃";
        case 'F': return L"斗";
        case 'N': return L"南";
        case 'W': return L"万";
        case 'J': return L"无";
        case 'G': return L"拆";
        case 'S': return L"牵";
        case 'C': return L"中";
        case 'H': return L"丰";
        case 'Y': return L"园";
        case 'B': return L"刀";
        case 'L': return L"乐";
        case 'T': return L"电";
        case 'Z': return L"酒";
        case 'R': return L"火攻";
        case 'V': return L"连环";
        case 'U': return L"兵粮";
        case 'E': {
            const char* nm = cardName(id);
            if (strcmp(nm, "诸葛连弩") == 0) return L"弩";
            if (strcmp(nm, "麒麟弓") == 0) return L"弓";
            if (strcmp(nm, "雌雄双股剑") == 0) return L"雌";
            if (strcmp(nm, "青龙偃月刀") == 0) return L"龙";
            if (strcmp(nm, "青釭剑") == 0) return L"青";
            if (strcmp(nm, "丈八蛇矛") == 0) return L"矛";
            if (strcmp(nm, "贯石斧") == 0) return L"斧";
            if (strcmp(nm, "方天画戟") == 0) return L"戟";
            if (strcmp(nm, "朱雀羽扇") == 0) return L"雀";
            if (strcmp(nm, "古锭刀") == 0) return L"古";
            if (strcmp(nm, "寒冰剑") == 0) return L"冰";
            if (strcmp(nm, "八卦阵") == 0) return L"卦";
            if (strcmp(nm, "白银狮子") == 0) return L"银";
            if (strcmp(nm, "藤甲") == 0) return L"藤";
            if (strcmp(nm, "仁王盾") == 0) return L"盾";
            if (strcmp(nm, "木牛流马") == 0) return L"木";
            if (strcmp(nm, "赤兔") == 0) return L"赤";
            if (strcmp(nm, "爪黄飞电") == 0) return L"黄";
            if (strcmp(nm, "绝影") == 0) return L"绝";
            if (strcmp(nm, "的卢") == 0) return L"的";
            if (strcmp(nm, "大宛") == 0) return L"宛";
            if (strcmp(nm, "紫骍") == 0) return L"紫";
            if (strcmp(nm, "骅骝") == 0) return L"骅";
            return L"装";
        }
    }
    return L"?";
}

inline CardColor cardColor(unsigned char id) {
    switch (cardType(id)) {
        case 'P': return {255, 100, 100};
        case 'K': {
            if (cardIsFire(id))   return {255, 100,  30};
            if (cardIsThunder(id)) return {100, 100, 255};
            return {240,  60,  60};
        }
        case 'D': return {100, 180, 100};
        case 'F': return {220, 150,  30};
        case 'N': return {180,  80, 200};
        case 'W': return {200, 120,  50};
        case 'J': return {160, 100, 220};
        case 'G': return {120, 160, 200};
        case 'S': return { 80, 200, 160};
        case 'C': return {100, 160, 220};
        case 'H': return {200, 180,  60};
        case 'Y': return {240, 140, 140};
        case 'B': return {200, 100, 100};
        case 'L': return {180, 140, 200};
        case 'T': return {220, 200,  50};
        case 'Z': return {180, 120,  40};
        case 'R': return {255, 140,   0};
        case 'V': return {100, 140, 180};
        case 'U': return {160, 160, 100};
        case 'E': return { 80, 160, 200};
    }
    return {150, 150, 150};
}

// 旧接口兼容 (用类型码)
inline const char* cardNameByType(char c) {
    switch (c) {
        case 'P': return "桃";
        case 'K': return "杀";
        case 'D': return "闪";
        case 'F': return "决斗";
        case 'N': return "南蛮入侵";
        case 'W': return "万箭齐发";
        case 'J': return "无懈可击";
        case 'G': return "过河拆桥";
        case 'S': return "顺手牵羊";
        case 'C': return "无中生有";
        case 'H': return "五谷丰登";
        case 'Y': return "桃园结义";
        case 'B': return "借刀杀人";
        case 'L': return "乐不思蜀";
        case 'T': return "闪电";
        case 'Z': return "酒";
        case 'R': return "火攻";
        case 'V': return "铁索连环";
        case 'U': return "兵粮寸断";
    }
    return "";
}

inline bool isRedSuit(Suit s) {
    return s == SUIT_HEART || s == SUIT_DIAMOND;
}

inline bool isBlackSuit(Suit s) {
    return s == SUIT_SPADE || s == SUIT_CLUB;
}

// ---- 牌组文件解析 (from 牌组.txt) ----
// 解析牌组文件，生成CardDef数组
// 文件格式:
//   点数A
//   * 红桃：card1、card2、card3
//   * 方片：card1、card2、card3
//   ...
inline std::vector<CardDef> parseDeckFile(const char* filename) {
    std::vector<CardDef> deck;
    std::ifstream file(filename);
    if (!file.is_open()) return deck;

    std::string line;
    int currentRank = 0;
    Suit currentSuit = SUIT_HEART;

    while (std::getline(file, line)) {
        // 去掉行尾的\r
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        // 检查是否是点数行: "点数A", "点数2", ..., "点数K"
        if (line.size() > 4 && line[0] == -28 && line[1] == -72) {  // UTF-8 for 数... simpler: check first 2 bytes
            // Simpler: check for "点数" prefix
            const char* prefix = "点数";
            if (strncmp(line.c_str(), prefix, strlen(prefix)) == 0) {
                std::string rankStr = line.substr(strlen(prefix));
                if (rankStr == "A") currentRank = 1;
                else if (rankStr == "J") currentRank = 11;
                else if (rankStr == "Q") currentRank = 12;
                else if (rankStr == "K") currentRank = 13;
                else currentRank = atoi(rankStr.c_str());
            }
            continue;
        }
        // Check if starts with "点数" using strncmp
        if (strncmp(line.c_str(), "\xe7\x82\xb9\xe6\x95\xb0", 6) == 0) {  // "点数" in UTF-8
            std::string rankStr = line.substr(6);  // after "点数" (6 bytes)
            if (rankStr == "A") currentRank = 1;
            else if (rankStr == "J") currentRank = 11;
            else if (rankStr == "Q") currentRank = 12;
            else if (rankStr == "K") currentRank = 13;
            else currentRank = atoi(rankStr.c_str());
            continue;
        }

        // 检查花色行: " * 红桃：..." or " * 方片：..." etc
        // Find the suit keyword
        if (strstr(line.c_str(), "\xe7\xba\xa2\xe6\xa1\x83"))  // 红桃
            currentSuit = SUIT_HEART;
        else if (strstr(line.c_str(), "\xe9\xbb\x91\xe6\xa1\x83"))  // 黑桃
            currentSuit = SUIT_SPADE;
        else if (strstr(line.c_str(), "\xe6\x96\xb9\xe7\x89\x87"))  // 方片
            currentSuit = SUIT_DIAMOND;
        else if (strstr(line.c_str(), "\xe6\xa2\x85\xe8\x8a\xb1"))  // 梅花
            currentSuit = SUIT_CLUB;
        else
            continue;  // not a suit line

        // 提取卡牌名 (在"："之后，用"、"分隔)
        size_t colonPos = line.find("\xef\xbc\x9a");  // "：" fullwidth colon UTF-8
        if (colonPos == std::string::npos) continue;
        std::string cardsPart = line.substr(colonPos + 3);  // after "："

        // Split by "、"
        size_t start = 0;
        while (start < cardsPart.size()) {
            size_t end = cardsPart.find("\xe3\x80\x81", start);  // "、" UTF-8
            std::string cardName;
            if (end == std::string::npos) {
                cardName = cardsPart.substr(start);
            } else {
                cardName = cardsPart.substr(start, end - start);
            }
            // Trim
            while (!cardName.empty() && cardName.front() == ' ') cardName.erase(0, 1);
            while (!cardName.empty() && cardName.back() == ' ') cardName.pop_back();
            if (cardName.empty()) { start = end + 3; continue; }

            // Determine type and properties
            char type = 'K';
            int range = 0;
            int mountDist = 0;
            bool isFire = false;
            bool isThunder = false;
            bool isBlack = (currentSuit == SUIT_SPADE || currentSuit == SUIT_CLUB);
            const char* desc = "";

            // Map card name to properties
            if (cardName == "\xe6\x9d\x80") { type = 'K'; desc = "\xe5\x9f\xba\xe7\xa1\x80\xe6\x94\xbb\xe5\x87\xbb"; }  // 杀
            else if (cardName == "\xe9\x97\xaa") { type = 'D'; desc = "\xe8\xba\xb2\xe9\x81\xbf\xe6\x9d\x80"; }  // 闪
            else if (cardName == "\xe6\xa1\x83") { type = 'P'; desc = "\xe5\x9b\x9e" "1" "\xe4\xbd\x93\xe5\x8a\x9b/\xe6\x95\x91\xe6\xbf\x92\xe6\xad\xbb"; }  // 桃
            else if (cardName == "\xe7\x81\xab\xe6\x9d\x80") { type = 'K'; isFire = true; desc = "\xe7\x81\xab\xe5\xb1\x9e\xe6\x80\xa7\xe6\x9d\x80"; }  // 火杀
            else if (cardName == "\xe9\x9b\xb7\xe6\x9d\x80") { type = 'K'; isThunder = true; desc = "\xe9\x9b\xb7\xe5\xb1\x9e\xe6\x80\xa7\xe6\x9d\x80"; }  // 雷杀
            else if (cardName == "\xe9\x85\x92") { type = 'Z'; desc = "\xe4\xb8\x8b\xe5\xbc\xa0\xe6\x9d\x80\xe4\xbc\xa4\xe5\xae\xb3+1"; }  // 酒
            else if (cardName == "\xe7\x81\xab\xe6\x94\xbb") { type = 'R'; isFire = true; desc = "\xe7\x9b\xae\xe6\xa0\x87\xe5\xb1\x95\xe7\xa4\xba\xe6\x89\x8b\xe7\x89\x8c\xe5\xbc\x83\xe5\x90\x8c\xe8\x8a\xb1\xe8\x89\xb2"; }  // 火攻
            else if (cardName == "\xe5\x86\xb3\xe6\x96\x97") { type = 'F'; desc = "\xe4\xba\x92\xe5\x87\xba\xe6\x9d\x80\xe6\x8b\xbc\xe7\x82\xb9"; }  // 决斗
            else if (cardName == "\xe5\x8d\x97\xe8\x9b\xae\xe5\x85\xa5\xe4\xbe\xb5") { type = 'N'; desc = "\xe7\xbe\xa4\xe4\xbd\x93:\xe6\x89\x80\xe6\x9c\x89\xe4\xba\xba\xe5\x87\xba\xe6\x9d\x80"; }  // 南蛮入侵
            else if (cardName == "\xe4\xb8\x87\xe7\xae\xad\xe9\xbd\x90\xe5\x8f\x91") { type = 'W'; desc = "\xe7\xbe\xa4\xe4\xbd\x93:\xe6\x89\x80\xe6\x9c\x89\xe4\xba\xba\xe5\x87\xba\xe9\x97\xaa"; }  // 万箭齐发
            else if (cardName == "\xe6\x97\xa0\xe6\x87\x88\xe5\x8f\xaf\xe5\x87\xbb") { type = 'J'; desc = "\xe6\x8a\xb5\xe6\xb6\x88\xe9\x94\xa6\xe5\x9b\x8a\xe6\x95\x88\xe6\x9e\x9c"; }  // 无懈可击
            else if (cardName == "\xe8\xbf\x87\xe6\xb2\xb3\xe6\x8b\x86\xe6\xa1\xa5") { type = 'G'; desc = "\xe6\x8b\x86\xe5\xaf\xb9\xe6\x96\xb9" "1" "\xe5\xbc\xa0\xe7\x89\x8c"; }  // 过河拆桥
            else if (cardName == "\xe9\xa1\xba\xe6\x89\x8b\xe7\x89\xb5\xe7\xbe\x8a") { type = 'S'; desc = "\xe8\xb7\x9d\xe7\xa6\xbb" "1" "\xe5\x86\x85\xe6\x8b\xbf\xe5\xaf\xb9\xe6\x96\xb9" "1" "\xe5\xbc\xa0\xe7\x89\x8c"; }  // 顺手牵羊
            else if (cardName == "\xe6\x97\xa0\xe4\xb8\xad\xe7\x94\x9f\xe6\x9c\x89") { type = 'C'; desc = "\xe6\x91\xb8" "2" "\xe5\xbc\xa0\xe7\x89\x8c"; }  // 无中生有
            else if (cardName == "\xe4\xba\x94\xe8\xb0\xb7\xe4\xb8\xb0\xe7\x99\xbb") { type = 'H'; desc = "\xe4\xba\xae\xe5\x87\xbaN\xe5\xbc\xa0\xe7\x89\x8c\xe4\xbe\x9d\xe6\xac\xa1\xe9\x80\x89\xe8\xb5\xb0"; }  // 五谷丰登
            else if (cardName == "\xe6\xa1\x83\xe5\x9b\xad\xe7\xbb\x93\xe4\xb9\x89") { type = 'Y'; desc = "\xe5\x85\xa8\xe4\xbd\x93\xe5\x9b\x9e" "1" "\xe4\xbd\x93\xe5\x8a\x9b"; }  // 桃园结义
            else if (cardName == "\xe5\x80\x9f\xe5\x88\x80\xe6\x9d\x80\xe4\xba\xba") { type = 'B'; desc = "\xe8\xae\xa9\xe8\xa3\x85\xe5\xa4\x87\xe6\xad\xa6\xe5\x99\xa8\xe8\x80\x85\xe6\x94\xbb\xe5\x87\xbb\xe7\x9b\xae\xe6\xa0\x87"; }  // 借刀杀人
            else if (cardName == "\xe4\xb9\x90\xe4\xb8\x8d\xe6\x80\x9d\xe8\x9c\x80") { type = 'L'; desc = "\xe5\xbb\xb6\xe6\x97\xb6:\xe5\x88\xa4\xe5\xae\x9a\xe9\x9d\x9e\xe7\xba\xa2\xe6\xa1\x83\xe8\xb7\xb3\xe8\xbf\x87\xe5\x87\xba\xe7\x89\x8c"; }  // 乐不思蜀
            else if (cardName == "\xe9\x97\xaa\xe7\x94\xb5") { type = 'T'; desc = "\xe5\xbb\xb6\xe6\x97\xb6:\xe5\x88\xa4\xe5\xae\x9a\xe9\xbb\x91\xe6\xa1\x83" "2-9" "\xe5\x8f\x97" "3" "\xe4\xbc\xa4\xe5\xae\xb3"; }  // 闪电
            else if (cardName == "\xe5\x85\xb5\xe7\xb2\xae\xe5\xaf\xb8\xe6\x96\xad") { type = 'U'; desc = "\xe5\xbb\xb6\xe6\x97\xb6:\xe5\x88\xa4\xe5\xae\x9a\xe9\x9d\x9e\xe6\xa2\x85\xe8\x8a\xb1\xe8\xb7\xb3\xe8\xbf\x87\xe6\x91\xb8\xe7\x89\x8c"; }  // 兵粮寸断
            else if (cardName == "\xe9\x93\x81\xe7\xb4\xa2\xe8\xbf\x9e\xe7\x8e\xaf") { type = 'V'; desc = "\xe8\xbf\x9e\xe9\x94\x81\xe4\xb8\xa4\xe5\x90\x8d\xe7\x8e\xa9\xe5\xae\xb6\xe5\x85\xb1\xe5\x8f\x97\xe4\xbc\xa4\xe5\xae\xb3"; }  // 铁索连环
            // Equipment
            else if (cardName == "\xe8\xaf\xb8\xe8\x91\x9b\xe8\xbf\x9e\xe5\xbc\xa9") { type = 'E'; range = 1; desc = "\xe6\xad\xa6\xe5\x99\xa8[1]\xe6\x97\xa0\xe9\x99\x90\xe5\x87\xba\xe6\x9d\x80"; }  // 诸葛连弩
            else if (cardName == "\xe9\xba\x92\xe9\xba\x9f\xe5\xbc\x93") { type = 'E'; range = 5; desc = "\xe6\xad\xa6\xe5\x99\xa8[5]\xe6\x9d\x80\xe4\xb8\xad\xe5\x8f\xaf\xe6\x8b\x86\xe5\x9d\x90\xe9\xaa\x91"; }  // 麒麟弓
            else if (cardName == "\xe6\x9c\xb1\xe9\x9b\x80\xe7\xbe\xbd\xe6\x89\x87") { type = 'E'; range = 4; desc = "\xe6\xad\xa6\xe5\x99\xa8[4]\xe7\x81\xab\xe6\x9d\x80\xe4\xb8\x8d\xe5\x8f\xaf\xe9\x97\xaa\xe9\x81\xbf"; }  // 朱雀羽扇
            else if (cardName == "\xe5\x8f\xa4\xe9\x94\xad\xe5\x88\x80") { type = 'E'; range = 2; desc = "\xe6\xad\xa6\xe5\x99\xa8[2]\xe7\x9b\xae\xe6\xa0\x87\xe7\xa9\xba\xe6\x89\x8b\xe7\x89\x8c\xe4\xbc\xa4\xe5\xae\xb3+1"; }  // 古锭刀
            else if (cardName == "\xe5\xaf\x92\xe5\x86\xb0\xe5\x89\x91") { type = 'E'; range = 2; desc = "\xe6\xad\xa6\xe5\x99\xa8[2]\xe5\xbc\x83" "2" "\xe7\x89\x8c\xe9\x98\xb2\xe9\x97\xaa"; }  // 寒冰剑
            else if (cardName == "\xe9\x9b\x8c\xe9\x9b\x84\xe5\x8f\x8c\xe8\x82\xa1\xe5\x89\x91") { type = 'E'; range = 2; desc = "\xe6\xad\xa6\xe5\x99\xa8[2]\xe5\xbc\x82\xe6\x80\xa7\xe5\x87\xba\xe6\x9d\x80\xe5\xaf\xb9\xe6\x96\xb9\xe5\xbc\x83\xe7\x89\x8c\xe6\x88\x96\xe4\xbd\xa0\xe6\x91\xb8\xe7\x89\x8c"; }  // 雌雄双股剑
            else if (cardName == "\xe9\x9d\x92\xe9\xbe\x99\xe5\x81\x83\xe6\x9c\x88\xe5\x88\x80") { type = 'E'; range = 3; desc = "\xe6\xad\xa6\xe5\x99\xa8[3]\xe6\x9d\x80\xe8\xa2\xab\xe9\x97\xaa\xe5\x8f\xaf\xe8\xbf\xbd\xe5\x88\x80"; }  // 青龙偃月刀
            else if (cardName == "\xe4\xb8\x88\xe5\x85\xab\xe8\x9b\x87\xe7\x9f\x9b") { type = 'E'; range = 3; desc = "\xe6\xad\xa6\xe5\x99\xa8[3]2\xe5\xbc\xa0\xe7\x89\x8c\xe5\xbd\x93\xe6\x9d\x80"; }  // 丈八蛇矛
            else if (cardName == "\xe8\xb4\xaf\xe7\x9f\xb3\xe6\x96\xa7") { type = 'E'; range = 3; desc = "\xe6\xad\xa6\xe5\x99\xa8[3]\xe6\x9d\x80\xe8\xa2\xab\xe9\x97\xaa\xe5\x8f\xaf\xe5\xbc\x83" "2" "\xe5\xbc\xba\xe4\xbc\xa4"; }  // 贯石斧
            else if (cardName == "\xe6\x96\xb9\xe5\xa4\xa9\xe7\x94\xbb\xe6\x88\x9f") { type = 'E'; range = 4; desc = "\xe6\xad\xa6\xe5\x99\xa8[4]\xe6\x9c\x80\xe5\x90\x8e\xe6\x89\x8b\xe7\x89\x8c\xe6\x9d\x80\xe5\x8f\xaf\xe6\x89\x93" "3" "\xe7\x9b\xae\xe6\xa0\x87"; }  // 方天画戟
            else if (cardName == "\xe9\x9d\x92\xe9\x87\xa9\xe5\x89\x91") { type = 'E'; range = 2; desc = "\xe6\xad\xa6\xe5\x99\xa8[2]\xe6\x97\xa0\xe8\xa7\x86\xe9\x98\xb2\xe5\x85\xb7"; }  // 青釭剑
            // Armor
            else if (cardName == "\xe5\x85\xab\xe5\x8d\xa6\xe9\x98\xb5") { type = 'E'; desc = "\xe9\x98\xb2\xe5\x85\xb7:\xe5\x88\xa4\xe5\xae\x9a\xe7\xba\xa2\xe7\x89\x8c\xe8\x87\xaa\xe5\x8a\xa8\xe6\x8c\xa1\xe6\x9d\x80"; }  // 八卦阵
            else if (cardName == "\xe8\x97\xa4\xe7\x94\xb2") { type = 'E'; desc = "\xe9\x98\xb2\xe5\x85\xb7:\xe6\x99\xae\xe9\x80\x9a\xe6\x9d\x80\xe5\x85\x8d\xe4\xbc\xa4\xe7\x81\xab\xe6\x9d\x80+1\xe4\xbc\xa4"; }  // 藤甲
            else if (cardName == "\xe4\xbb\x81\xe7\x8e\x8b\xe7\x9b\xbe") { type = 'E'; desc = "\xe9\x98\xb2\xe5\x85\xb7:\xe9\xbb\x91\xe8\x89\xb2\xe6\x9d\x80\xe6\x97\xa0\xe6\x95\x88"; }  // 仁王盾
            else if (cardName == "\xe7\x99\xbd\xe9\x93\xb6\xe7\x8b\xae\xe5\xad\x90") { type = 'E'; desc = "\xe9\x98\xb2\xe5\x85\xb7:\xe8\xa3\x85\xe5\xa4\x87\xe6\x97\xb6\xe5\x9b\x9e" "1" "\xe4\xbd\x93\xe5\x8a\x9b"; }  // 白银狮子
            else if (cardName == "\xe6\x9c\xa8\xe7\x89\x9b\xe6\xb5\x81\xe9\xa9\xac") { type = 'E'; desc = "\xe5\xae\x9d\xe7\x89\xa9:+1\xe6\x89\x8b\xe7\x89\x8c\xe4\xb8\x8a\xe9\x99\x90"; }  // 木牛流马
            // Mounts
            else if (cardName == "\xe8\xb5\xa4\xe5\x85\x94-1") { type = 'E'; mountDist = -1; desc = "-1\xe5\x9d\x90\xe9\xaa\x91"; }  // 赤兔-1
            else if (cardName == "\xe7\xbb\x9d\xe5\xbd\xb1+1") { type = 'E'; mountDist = 1; desc = "+1\xe5\x9d\x90\xe9\xaa\x91"; }  // 绝影+1
            else if (cardName == "\xe7\x9a\x84\xe5\x8d\xa2+1") { type = 'E'; mountDist = 1; desc = "+1\xe5\x9d\x90\xe9\xaa\x91"; }  // 的卢+1
            else if (cardName == "\xe7\x88\xaa\xe9\xbb\x84\xe9\xa3\x9e\xe7\x94\xb5+1") { type = 'E'; mountDist = 1; desc = "+1\xe5\x9d\x90\xe9\xaa\x91"; }  // 爪黄飞电+1
            else if (cardName == "\xe7\xb4\xab\xe9\xaa\x8d-1") { type = 'E'; mountDist = -1; desc = "-1\xe5\x9d\x90\xe9\xaa\x91"; }  // 紫骍-1
            else if (cardName == "\xe9\xaa\x85\xe9\xaa\x9d+1") { type = 'E'; mountDist = 1; desc = "+1\xe5\x9d\x90\xe9\xaa\x91"; }  // 骅骝+1
            else if (cardName == "\xe5\xa4\xa7\xe5\xae\x9b-1") { type = 'E'; mountDist = -1; desc = "-1\xe5\x9d\x90\xe9\xaa\x91"; }  // 大宛-1
            else {
                // Unknown card - default to basic kill
                type = 'K'; desc = "";
            }

            // Create a static copy of the name
            char* nameCopy = new char[cardName.size() + 1];
            strcpy(nameCopy, cardName.c_str());
            char* descCopy = new char[strlen(desc) + 1];
            strcpy(descCopy, desc);

            deck.push_back({currentSuit, (char)currentRank, type,
                           nameCopy, descCopy, range, mountDist,
                           isFire, isThunder, isBlack});

            if (end == std::string::npos) break;
            start = end + 3;  // skip past "、"
        }
    }
    return deck;
}
