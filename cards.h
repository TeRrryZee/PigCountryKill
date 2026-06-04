#pragma once
#include <cstring>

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

constexpr int DECK_SIZE = 162;
extern const CardDef CARD_DEFS[DECK_SIZE];

// ---- 辅助函数 ----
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
