#pragma once
#include <cstring>

// ====================================================================
//  猪国杀 — 完整卡牌定义 (104张，两套标准牌组)
// ====================================================================
//  花色: H=红桃 S=黑桃 D=方块 C=梅花
//  点数: 1-13 (A=1, J=11, Q=12, K=13)
//  卡牌ID: set*52 + suit*13 + (rank-1)  范围 0-103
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
};

// ---- 全部 104 张牌 ----
const CardDef CARD_DEFS[] = {
    // ============ 第一套 (0-51) ============
    // 红桃 0-12
    { SUIT_HEART,   1, 'Y', "桃园结义",   "全体回1体力", 0, 0 },
    { SUIT_HEART,   2, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_HEART,   3, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_HEART,   4, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_HEART,   5, 'E', "麒麟弓",     "武器[5]杀中可拆坐骑", 5, 0 },
    { SUIT_HEART,   6, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_HEART,   7, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_HEART,   8, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_HEART,   9, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_HEART,  10, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_HEART,  11, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_HEART,  12, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_HEART,  13, 'D', "闪",         "躲避杀", 0, 0 },
    // 黑桃 13-25
    { SUIT_SPADE,   1, 'F', "决斗",       "互出杀拼点", 0, 0 },
    { SUIT_SPADE,   2, 'E', "雌雄双股剑", "武器[2]异性出杀对方弃牌或你摸牌", 2, 0 },
    { SUIT_SPADE,   3, 'G', "过河拆桥",   "拆对方1张牌", 0, 0 },
    { SUIT_SPADE,   4, 'G', "过河拆桥",   "拆对方1张牌", 0, 0 },
    { SUIT_SPADE,   5, 'E', "青龙偃月刀", "武器[3]杀被闪可追刀", 3, 0 },
    { SUIT_SPADE,   6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0, 0 },
    { SUIT_SPADE,   7, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_SPADE,   8, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_SPADE,   9, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_SPADE,  10, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_SPADE,  11, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0 },
    { SUIT_SPADE,  12, 'G', "过河拆桥",   "拆对方1张牌", 0, 0 },
    { SUIT_SPADE,  13, 'N', "南蛮入侵",   "群体:所有人出杀", 0, 0 },
    // 方块 26-38
    { SUIT_DIAMOND, 1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1, 0 },
    { SUIT_DIAMOND, 2, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 3, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 4, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 5, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 6, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_DIAMOND, 7, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_DIAMOND, 8, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_DIAMOND, 9, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_DIAMOND,10, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_DIAMOND,11, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND,12, 'P', "桃",         "回1体力/救濒死", 0, 0 },
    { SUIT_DIAMOND,13, 'K', "杀",         "基础攻击", 0, 0 },
    // 梅花 39-51
    { SUIT_CLUB,    1, 'F', "决斗",       "互出杀拼点", 0, 0 },
    { SUIT_CLUB,    2, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    3, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    4, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    5, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    6, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    7, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    8, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    9, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,   10, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,   11, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,   12, 'B', "借刀杀人",   "让装备武器者攻击目标", 0, 0 },
    { SUIT_CLUB,   13, 'B', "借刀杀人",   "让装备武器者攻击目标", 0, 0 },

    // ============ 第二套 (52-103) ============
    // 红桃 52-64
    { SUIT_HEART,   1, 'W', "万箭齐发",   "群体:所有人出闪", 0, 0 },
    { SUIT_HEART,   2, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_HEART,   3, 'H', "五谷丰登",   "亮出N张牌依次选走", 0, 0 },
    { SUIT_HEART,   4, 'H', "五谷丰登",   "亮出N张牌依次选走", 0, 0 },
    { SUIT_HEART,   5, 'E', "赤兔",       "+1坐骑", 0, 1 },
    { SUIT_HEART,   6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0, 0 },
    { SUIT_HEART,   7, 'C', "无中生有",   "摸2张牌", 0, 0 },
    { SUIT_HEART,   8, 'C', "无中生有",   "摸2张牌", 0, 0 },
    { SUIT_HEART,   9, 'C', "无中生有",   "摸2张牌", 0, 0 },
    { SUIT_HEART,  10, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_HEART,  11, 'C', "无中生有",   "摸2张牌", 0, 0 },
    { SUIT_HEART,  12, 'G', "过河拆桥",   "拆对方1张牌", 0, 0 },
    { SUIT_HEART,  13, 'E', "爪黄飞电",   "+1坐骑", 0, 1 },
    // 黑桃 65-77
    { SUIT_SPADE,   1, 'T', "闪电",       "延时:判定黑桃2-9受3伤害", 0, 0 },
    { SUIT_SPADE,   2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0, 0 },
    { SUIT_SPADE,   3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0 },
    { SUIT_SPADE,   4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0 },
    { SUIT_SPADE,   5, 'E', "绝影",       "+1坐骑", 0, 1 },
    { SUIT_SPADE,   6, 'E', "青釭剑",     "武器[2]无视防具", 2, 0 },
    { SUIT_SPADE,   7, 'N', "南蛮入侵",   "群体:所有人出杀", 0, 0 },
    { SUIT_SPADE,   8, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_SPADE,   9, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_SPADE,  10, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_SPADE,  11, 'J', "无懈可击",   "抵消锦囊效果", 0, 0 },
    { SUIT_SPADE,  12, 'E', "丈八蛇矛",   "武器[3]2张牌当杀", 3, 0 },
    { SUIT_SPADE,  13, 'E', "大宛",       "-1坐骑", 0, -1 },
    // 方块 78-90
    { SUIT_DIAMOND, 1, 'F', "决斗",       "互出杀拼点", 0, 0 },
    { SUIT_DIAMOND, 2, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0 },
    { SUIT_DIAMOND, 4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0, 0 },
    { SUIT_DIAMOND, 5, 'E', "贯石斧",     "武器[3]杀被闪可弃2强伤", 3, 0 },
    { SUIT_DIAMOND, 6, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 7, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 8, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND, 9, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND,10, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND,11, 'D', "闪",         "躲避杀", 0, 0 },
    { SUIT_DIAMOND,12, 'E', "方天画戟",   "武器[4]最后手牌杀可打3目标", 4, 0 },
    { SUIT_DIAMOND,13, 'E', "紫骍",       "-1坐骑", 0, -1 },
    // 梅花 91-103
    { SUIT_CLUB,    1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1, 0 },
    { SUIT_CLUB,    2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0, 0 },
    { SUIT_CLUB,    3, 'G', "过河拆桥",   "拆对方1张牌", 0, 0 },
    { SUIT_CLUB,    4, 'G', "过河拆桥",   "拆对方1张牌", 0, 0 },
    { SUIT_CLUB,    5, 'E', "的卢",       "+1坐骑", 0, 1 },
    { SUIT_CLUB,    6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0, 0 },
    { SUIT_CLUB,    7, 'N', "南蛮入侵",   "群体:所有人出杀", 0, 0 },
    { SUIT_CLUB,    8, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,    9, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,   10, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,   11, 'K', "杀",         "基础攻击", 0, 0 },
    { SUIT_CLUB,   12, 'J', "无懈可击",   "抵消锦囊效果", 0, 0 },
    { SUIT_CLUB,   13, 'J', "无懈可击",   "抵消锦囊效果", 0, 0 },
};

constexpr int DECK_SIZE = 104;

// ---- 辅助函数 ----
inline const CardDef& cardDef(unsigned char id) { return CARD_DEFS[id]; }
inline char cardType(unsigned char id)           { return CARD_DEFS[id].type; }
inline const char* cardName(unsigned char id)    { return CARD_DEFS[id].name; }
inline Suit cardSuit(unsigned char id)           { return CARD_DEFS[id].suit; }
inline int  cardRank(unsigned char id)           { return CARD_DEFS[id].rank; }

inline const wchar_t* cardShortWchar(unsigned char id) {
    // 返回卡牌短名(用于迷你牌面)
    switch (cardType(id)) {
        case 'K': return L"杀";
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
        case 'E': {
            // 装备显示首字
            const char* nm = cardName(id);
            if (strcmp(nm, "诸葛连弩") == 0) return L"弩";
            if (strcmp(nm, "麒麟弓") == 0) return L"弓";
            if (strcmp(nm, "雌雄双股剑") == 0) return L"剑";
            if (strcmp(nm, "青龙偃月刀") == 0) return L"刀";
            if (strcmp(nm, "青釭剑") == 0) return L"剑";
            if (strcmp(nm, "丈八蛇矛") == 0) return L"矛";
            if (strcmp(nm, "贯石斧") == 0) return L"斧";
            if (strcmp(nm, "方天画戟") == 0) return L"戟";
            if (strcmp(nm, "八卦阵") == 0) return L"阵";
            if (strcmp(nm, "赤兔") == 0) return L"赤";
            if (strcmp(nm, "爪黄飞电") == 0) return L"电";
            if (strcmp(nm, "绝影") == 0) return L"影";
            if (strcmp(nm, "的卢") == 0) return L"卢";
            if (strcmp(nm, "大宛") == 0) return L"宛";
            if (strcmp(nm, "紫骍") == 0) return L"紫";
            return L"装";
        }
    }
    return L"?";
}

inline CardColor cardColor(unsigned char id) {
    switch (cardType(id)) {
        case 'P': return {255, 100, 100};
        case 'K': return {240,  60,  60};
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
    }
    return "";
}
