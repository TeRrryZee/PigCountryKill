#pragma once
#include <cstdint>
#include <deque>
#include "core/cards.h"

namespace pig {

enum PigCharacter : uint8_t {
    CHAR_NONE      = 0,  // 原版猪将（无技能）
    CHAR_CUIPI     = 1,  // 脆皮猪
    CHAR_TIANYU    = 2,  // 舔芋猪
    CHAR_QIMO      = 3,  // 期末猪
    CHAR_DAOYUAN   = 4,  // 导员猪
    CHAR_YUQIU     = 5,  // 羽球猪
    CHAR_QINGZHONG = 6,  // 轻重猪
    CHAR_JIAHAO    = 7,  // 嘉豪猪
    CHAR_JIAXIN    = 8,  // 嘉欣猪
    CHAR_KUNKUN    = 9,  // 困困猪
    CHAR_EE        = 10, // 饿饿猪
    CHAR_ZAOBA     = 11, // 早八猪
    CHAR_DAGONG    = 12, // 打工猪
    CHAR_COUNT     = 13,
    CHAR_STAT_COUNT = CHAR_COUNT - 1 // 12 个具名角色（不含 CHAR_NONE）
};

struct CharacterDef {
    PigCharacter id;
    const char*  assetKey;
    const char*  name;
    const wchar_t* nameW;
    const char*  title;
    const char*  skill1Name;
    const char*  skill1Desc;
    const char*  skill2Name;
    const char*  skill2Desc;
    int          baseHp;
    int          skillCount;
    int          negLockCount;
};

// 索引与 PigCharacter 枚举 0..12 严格一一对应（修复 B-12）
extern const CharacterDef CHAR_DEFS[CHAR_COUNT];

const CharacterDef& charDef(PigCharacter c);
const char*         charName(PigCharacter c);
const wchar_t*      charShortW(PigCharacter c);
const char*         charTitle(PigCharacter c);
const char*         charAssetKey(PigCharacter c);
int                 charBaseHp(PigCharacter c);

inline bool isCuipi(PigCharacter c)     { return c == CHAR_CUIPI; }
inline bool isTianyu(PigCharacter c)    { return c == CHAR_TIANYU; }
inline bool isQimo(PigCharacter c)      { return c == CHAR_QIMO; }
inline bool isDaoyuan(PigCharacter c)   { return c == CHAR_DAOYUAN; }
inline bool isYuqiu(PigCharacter c)     { return c == CHAR_YUQIU; }
inline bool isQingzhong(PigCharacter c) { return c == CHAR_QINGZHONG; }
inline bool isJiahao(PigCharacter c)    { return c == CHAR_JIAHAO; }
inline bool isJiaxin(PigCharacter c)    { return c == CHAR_JIAXIN; }
inline bool isKunkun(PigCharacter c)    { return c == CHAR_KUNKUN; }
inline bool isEe(PigCharacter c)        { return c == CHAR_EE; }
inline bool isZaoba(PigCharacter c)     { return c == CHAR_ZAOBA; }
inline bool isDagong(PigCharacter c)    { return c == CHAR_DAGONG; }
inline bool isNone(PigCharacter c)      { return c == CHAR_NONE; }

bool canUseAsType(PigCharacter ch, CardId cardId, char desiredType, bool& undodgeable);
bool hasSuitInHand(const std::deque<CardId>& hand, Suit suit);

} // namespace pig
