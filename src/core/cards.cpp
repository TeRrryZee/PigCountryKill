#include "core/cards.h"

#include <cstring>

namespace pig {

const CardDef CARD_DEFS[DECK_SIZE] = {
    // ============ 点数A (1) ============
    { SUIT_HEART,    1, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_HEART,    1, 'W', "万箭齐发",   "群体:所有人出闪", 0,  0, false, false, false },
    { SUIT_HEART,    1, 'Y', "桃园结义",   "全体回1体力", 0,  0, false, false, false },
    { SUIT_DIAMOND,  1, 'F', "决斗",       "互出杀拼点", 0,  0, false, false, false },
    { SUIT_DIAMOND,  1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1,  0, false, false, false },
    { SUIT_DIAMOND,  1, 'E', "朱雀羽扇",   "武器[4]火杀不可闪避", 4,  0, false, false, false },
    { SUIT_SPADE,    1, 'F', "决斗",       "互出杀拼点", 0,  0, false, false, true },
    { SUIT_SPADE,    1, 'T', "闪电",       "延时:判定黑桃2-9受3伤害", 0,  0, false, false, true },
    { SUIT_SPADE,    1, 'E', "古锭刀",     "武器[2]目标空手牌伤害+1", 2,  0, false, false, true },
    { SUIT_CLUB,     1, 'F', "决斗",       "互出杀拼点", 0,  0, false, false, true },
    { SUIT_CLUB,     1, 'E', "诸葛连弩",   "武器[1]无限出杀", 1,  0, false, false, true },
    { SUIT_CLUB,     1, 'E', "白银狮子",   "防具:装备时回1体力", 0,  0, false, false, true },

    // ============ 点数2 ============
    { SUIT_HEART,    2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    2, 'R', "火攻",       "目标展示手牌弃同花色", 0,  0, true, false, false },
    { SUIT_DIAMOND,  2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  2, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  2, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_SPADE,    2, 'E', "雌雄双股剑", "武器[2]出杀对方弃1牌", 2,  0, false, false, true },
    { SUIT_SPADE,    2, 'E', "寒冰剑",     "武器[2]弃2牌防闪", 2,  0, false, false, true },
    { SUIT_SPADE,    2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0,  0, false, false, true },
    { SUIT_SPADE,    2, 'E', "藤甲",       "防具:普通杀免伤火杀+1伤", 0,  0, false, false, true },
    { SUIT_CLUB,     2, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     2, 'E', "八卦阵",     "防具:判定红牌自动挡杀", 0,  0, false, false, true },
    { SUIT_CLUB,     2, 'E', "仁王盾",     "防具:黑色杀无效", 0,  0, false, false, true },
    { SUIT_CLUB,     2, 'E', "藤甲",       "防具:普通杀免伤火杀+1伤", 0,  0, false, false, true },

    // ============ 点数3 ============
    { SUIT_HEART,    3, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    3, 'R', "火攻",       "目标展示手牌弃同花色", 0,  0, true, false, false },
    { SUIT_HEART,    3, 'H', "五谷丰登",   "全体摸1张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  3, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  3, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_DIAMOND,  3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,    3, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, true },
    { SUIT_SPADE,    3, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, true },
    { SUIT_SPADE,    3, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, true },
    { SUIT_CLUB,     3, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     3, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, true },
    { SUIT_CLUB,     3, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, true },

    // ============ 点数4 ============
    { SUIT_HEART,    4, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_HEART,    4, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    4, 'H', "五谷丰登",   "全体摸1张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  4, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_DIAMOND,  4, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, false },
    { SUIT_SPADE,    4, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_SPADE,    4, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, true },
    { SUIT_SPADE,    4, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, true },
    { SUIT_CLUB,     4, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     4, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, true },
    { SUIT_CLUB,     4, 'U', "兵粮寸断",   "延时:判定非梅花跳过摸牌", 0,  0, false, false, true },

    // ============ 点数5 ============
    { SUIT_HEART,    5, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    5, 'E', "麒麟弓",     "武器[5]杀中可拆坐骑", 5,  0, false, false, false },
    { SUIT_HEART,    5, 'E', "赤兔",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_DIAMOND,  5, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_DIAMOND,  5, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  5, 'E', "贯石斧",     "武器[3]杀被闪可弃2强伤", 3,  0, false, false, false },
    { SUIT_DIAMOND,  5, 'E', "木牛流马",   "宝物:+1手牌上限", 0,  0, false, false, false },
    { SUIT_SPADE,    5, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_SPADE,    5, 'E', "青龙偃月刀", "武器[3]杀被闪可追刀", 3,  0, false, false, true },
    { SUIT_SPADE,    5, 'E', "绝影",       "+1坐骑", 0,  1, false, false, true },
    { SUIT_CLUB,     5, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     5, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_CLUB,     5, 'E', "的卢",       "+1坐骑", 0,  1, false, false, true },

    // ============ 点数6 ============
    { SUIT_HEART,    6, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    6, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  6, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  6, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  6, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,    6, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_SPADE,    6, 'E', "青釭剑",     "武器[2]无视防具", 2,  0, false, false, true },
    { SUIT_SPADE,    6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0,  0, false, false, true },
    { SUIT_CLUB,     6, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     6, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_CLUB,     6, 'L', "乐不思蜀",   "延时:判定非红桃跳过出牌", 0,  0, false, false, true },

    // ============ 点数7 ============
    { SUIT_HEART,    7, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_HEART,    7, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    7, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  7, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  7, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  7, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,    7, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_SPADE,    7, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_SPADE,    7, 'N', "南蛮入侵",   "群体:所有人出杀", 0,  0, false, false, true },
    { SUIT_CLUB,     7, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     7, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_CLUB,     7, 'N', "南蛮入侵",   "群体:所有人出杀", 0,  0, false, false, true },

    // ============ 点数8 ============
    { SUIT_HEART,    8, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    8, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    8, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  8, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  8, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  8, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,    8, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_SPADE,    8, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_SPADE,    8, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },
    { SUIT_CLUB,     8, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     8, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     8, 'K', "雷杀",       "雷属性杀", 0,  0, false, true, true },

    // ============ 点数9 ============
    { SUIT_HEART,    9, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,    9, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,    9, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND,  9, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, false },
    { SUIT_SPADE,    9, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_SPADE,    9, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_SPADE,    9, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, true },
    { SUIT_CLUB,     9, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     9, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,     9, 'Z', "酒",         "下张杀伤害+1", 0,  0, false, false, true },

    // ============ 点数10 ============
    { SUIT_HEART,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_HEART,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_HEART,   10, 'K', "火杀",       "火属性杀", 0,  0, true, false, false },
    { SUIT_DIAMOND, 10, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND, 10, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND, 10, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_SPADE,   10, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_SPADE,   10, 'U', "兵粮寸断",   "延时:判定非梅花跳过摸牌", 0,  0, false, false, true },
    { SUIT_CLUB,    10, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    10, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    10, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, true },

    // ============ 点数J (11) ============
    { SUIT_HEART,   11, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_HEART,   11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,   11, 'C', "无中生有",   "摸2张牌", 0,  0, false, false, false },
    { SUIT_DIAMOND, 11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND, 11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_DIAMOND, 11, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_SPADE,   11, 'S', "顺手牵羊",   "距离1内拿对方1张牌", 0,  0, false, false, true },
    { SUIT_SPADE,   11, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, true },
    { SUIT_SPADE,   11, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, true },
    { SUIT_CLUB,    11, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    11, 'K', "杀",         "基础攻击", 0,  0, false, false, true },
    { SUIT_CLUB,    11, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, true },

    // ============ 点数Q (12) ============
    { SUIT_HEART,   12, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,   12, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_HEART,   12, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, false },
    { SUIT_HEART,   12, 'T', "闪电",       "延时:判定黑桃2-9受3伤害", 0,  0, false, false, false },
    { SUIT_DIAMOND, 12, 'P', "桃",         "回1体力/救濒死", 0,  0, false, false, false },
    { SUIT_DIAMOND, 12, 'R', "火攻",       "目标展示手牌弃同花色", 0,  0, true, false, false },
    { SUIT_DIAMOND, 12, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_DIAMOND, 12, 'E', "方天画戟",   "武器[4]最后手牌杀可打3目标", 4,  0, false, false, false },
    { SUIT_SPADE,   12, 'G', "过河拆桥",   "拆对方1张牌", 0,  0, false, false, true },
    { SUIT_SPADE,   12, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, true },
    { SUIT_SPADE,   12, 'E', "丈八蛇矛",   "武器[3]2张牌当杀", 3,  0, false, false, true },
    { SUIT_CLUB,    12, 'B', "借刀杀人",   "让装备武器者攻击目标", 0,  0, false, false, true },
    { SUIT_CLUB,    12, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, true },
    { SUIT_CLUB,    12, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, true },

    // ============ 点数K (13) ============
    { SUIT_HEART,   13, 'D', "闪",         "躲避杀", 0,  0, false, false, false },
    { SUIT_HEART,   13, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, false },
    { SUIT_HEART,   13, 'E', "爪黄飞电",   "+1坐骑", 0,  1, false, false, false },
    { SUIT_DIAMOND, 13, 'K', "杀",         "基础攻击", 0,  0, false, false, false },
    { SUIT_DIAMOND, 13, 'E', "紫骍",       "-1坐骑", 0, -1, false, false, false },
    { SUIT_DIAMOND, 13, 'E', "骅骝",       "+1坐骑", 0,  1, false, false, false },
    { SUIT_SPADE,   13, 'N', "南蛮入侵",   "群体:所有人出杀", 0,  0, false, false, true },
    { SUIT_SPADE,   13, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, true },
    { SUIT_SPADE,   13, 'E', "大宛",       "-1坐骑", 0, -1, false, false, true },
    { SUIT_CLUB,    13, 'B', "借刀杀人",   "让装备武器者攻击目标", 0,  0, false, false, true },
    { SUIT_CLUB,    13, 'V', "铁索连环",   "连锁两名玩家共受伤害", 0,  0, false, false, true },
    { SUIT_CLUB,    13, 'J', "无懈可击",   "抵消锦囊效果", 0,  0, false, false, true },
};

static const CardDef kInvalidCardDef = {
    SUIT_HEART, 0, '?', "未知牌", "", 0, 0, false, false, false
};

const wchar_t* suitSymbol(Suit s) {
    switch (s) {
        case SUIT_HEART:   return L"♥";
        case SUIT_SPADE:   return L"♠";
        case SUIT_DIAMOND: return L"♦";
        case SUIT_CLUB:    return L"♣";
    }
    return L"";
}

const char* suitName(Suit s) {
    switch (s) {
        case SUIT_HEART:   return "红桃";
        case SUIT_SPADE:   return "黑桃";
        case SUIT_DIAMOND: return "方块";
        case SUIT_CLUB:    return "梅花";
    }
    return "";
}

const CardDef& cardDef(CardId id) {
    return isValidCardId(id) ? CARD_DEFS[id] : kInvalidCardDef;
}

char cardType(CardId id)           { return cardDef(id).type; }
const char* cardName(CardId id)    { return cardDef(id).name; }
Suit cardSuit(CardId id)           { return cardDef(id).suit; }
int  cardRank(CardId id)           { return static_cast<int>(cardDef(id).rank); }
bool cardIsFire(CardId id)         { return cardDef(id).isFire; }
bool cardIsThunder(CardId id)      { return cardDef(id).isThunder; }
bool cardIsBlack(CardId id)        { return isValidCardId(id) && isBlackSuit(CARD_DEFS[id].suit); }

bool cardIsBasic(CardId id) {
    const char t = cardType(id);
    return t == 'K' || t == 'D' || t == 'P' || t == 'Z';
}

bool cardIsDelayed(CardId id) {
    const char t = cardType(id);
    return t == 'L' || t == 'T' || t == 'U';
}

bool cardIsTrick(CardId id) {
    const char t = cardType(id);
    return t == 'F' || t == 'N' || t == 'W' || t == 'J' || t == 'G' ||
           t == 'S' || t == 'C' || t == 'H' || t == 'Y' || t == 'B' ||
           t == 'R' || t == 'V' || t == 'L' || t == 'T' || t == 'U';
}

EquipKind cardEquipKind(CardId id) {
    const CardDef& d = cardDef(id);
    if (d.type != 'E') return EquipKind::None;
    if (d.range > 0) return EquipKind::Weapon;
    if (d.mountDist > 0) return EquipKind::MountP1;
    if (d.mountDist < 0) return EquipKind::MountM1;
    return EquipKind::Armor;
}

CardArtCategory cardArtCategory(CardId id) {
    const CardDef& d = cardDef(id);
    switch (d.type) {
        case 'K': return (d.isFire || d.isThunder) ? CardArtCategory::ElemKill : CardArtCategory::Kill;
        case 'D': return CardArtCategory::Dodge;
        case 'P': return CardArtCategory::Peach;
        case 'Z': return CardArtCategory::Wine;
        case 'F': return CardArtCategory::Duel;
        case 'N':
        case 'W': return CardArtCategory::Aoe;
        case 'L':
        case 'T':
        case 'U': return CardArtCategory::Delayed;
        case 'E':
            switch (cardEquipKind(id)) {
                case EquipKind::Weapon:  return CardArtCategory::Weapon;
                case EquipKind::Armor:   return CardArtCategory::Armor;
                case EquipKind::MountP1:
                case EquipKind::MountM1: return CardArtCategory::Mount;
                default:                 return CardArtCategory::Armor;
            }
        default:
            return CardArtCategory::Trick;
    }
}

const wchar_t* cardShortWchar(CardId id) {
    switch (cardType(id)) {
        case 'K':
            if (cardIsFire(id)) return L"火杀";
            if (cardIsThunder(id)) return L"雷杀";
            return L"杀";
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
        case 'R': return L"火";
        case 'V': return L"链";
        case 'U': return L"粮";
        case 'E': {
            const char* nm = cardName(id);
            if (std::strcmp(nm, "诸葛连弩") == 0) return L"弩";
            if (std::strcmp(nm, "麒麟弓") == 0) return L"弓";
            if (std::strcmp(nm, "雌雄双股剑") == 0) return L"雌";
            if (std::strcmp(nm, "青龙偃月刀") == 0) return L"龙";
            if (std::strcmp(nm, "青釭剑") == 0) return L"青";
            if (std::strcmp(nm, "丈八蛇矛") == 0) return L"矛";
            if (std::strcmp(nm, "贯石斧") == 0) return L"斧";
            if (std::strcmp(nm, "方天画戟") == 0) return L"戟";
            if (std::strcmp(nm, "朱雀羽扇") == 0) return L"雀";
            if (std::strcmp(nm, "古锭刀") == 0) return L"古";
            if (std::strcmp(nm, "寒冰剑") == 0) return L"冰";
            if (std::strcmp(nm, "八卦阵") == 0) return L"卦";
            if (std::strcmp(nm, "白银狮子") == 0) return L"银";
            if (std::strcmp(nm, "藤甲") == 0) return L"藤";
            if (std::strcmp(nm, "仁王盾") == 0) return L"盾";
            if (std::strcmp(nm, "木牛流马") == 0) return L"木";
            if (std::strcmp(nm, "赤兔") == 0) return L"赤";
            if (std::strcmp(nm, "爪黄飞电") == 0) return L"黄";
            if (std::strcmp(nm, "绝影") == 0) return L"绝";
            if (std::strcmp(nm, "的卢") == 0) return L"的";
            if (std::strcmp(nm, "大宛") == 0) return L"宛";
            if (std::strcmp(nm, "紫骍") == 0) return L"紫";
            if (std::strcmp(nm, "骅骝") == 0) return L"骅";
            return L"装";
        }
    }
    return L"?";
}

CardColor cardColor(CardId id) {
    switch (cardType(id)) {
        case 'P': return { 34, 181, 133 }; // 翡翠回春
        case 'K':
            if (cardIsFire(id))    return { 232,  93,  53 }; // 烈焰
            if (cardIsThunder(id)) return {  95, 118, 224 }; // 雷霆
            return { 217,  67,  78 }; // 朱砂
        case 'D': return {  59, 130, 196 }; // 靛青
        case 'Z': return { 202, 138,  45 }; // 鎏金琥珀
        case 'F': return { 214, 115,  48 };
        case 'N':
        case 'W': return { 176,  72, 138 };
        case 'J': return { 139,  92, 246 }; // 紫檀
        case 'G':
        case 'S':
        case 'C':
        case 'H':
        case 'Y':
        case 'B':
        case 'R':
        case 'V': return { 114,  88, 194 };
        case 'L':
        case 'T':
        case 'U': return { 155,  81, 224 };
        case 'E': return { 184, 146,  76 }; // 鎏金神兵
        default:  return { 120, 124, 132 };
    }
}

const char* cardNameByType(char typeCode) {
    switch (typeCode) {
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

} // namespace pig
