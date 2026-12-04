#pragma once
#include <cstdint>

namespace pig {

using CardId = uint8_t;
constexpr CardId kNoCard   = 0xFF;
constexpr int    DECK_SIZE = 162;

enum Suit : uint8_t {
    SUIT_HEART   = 0,
    SUIT_SPADE   = 1,
    SUIT_DIAMOND = 2,
    SUIT_CLUB    = 3
};

enum class EquipKind : uint8_t {
    None    = 0,
    Weapon  = 1,
    Armor   = 2,
    MountP1 = 3,
    MountM1 = 4
};

enum class CardArtCategory : uint8_t {
    Kill = 0,
    ElemKill,
    Dodge,
    Peach,
    Wine,
    Duel,
    Aoe,
    Trick,
    Delayed,
    Weapon,
    Armor,
    Mount,
    Count
};

struct CardColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

struct CardDef {
    Suit        suit;
    uint8_t     rank;       // 1..13
    char        type;       // K,D,P,F,N,W,J,G,S,C,H,Y,B,L,T,E,Z,R,V,U
    const char* name;
    const char* desc;
    int         range;      // 武器射程(0=非武器)
    int         mountDist;  // +1 / -1 / 0
    bool        isFire;
    bool        isThunder;
    bool        isBlack;    // 统一按花色(♠/♣)判定
};

extern const CardDef CARD_DEFS[DECK_SIZE];

inline bool isValidCardId(CardId id) {
    return id < DECK_SIZE;
}

inline bool isRedSuit(Suit s) {
    return s == SUIT_HEART || s == SUIT_DIAMOND;
}

inline bool isBlackSuit(Suit s) {
    return s == SUIT_SPADE || s == SUIT_CLUB;
}

const wchar_t* suitSymbol(Suit s);
const char*    suitName(Suit s);

const CardDef&  cardDef(CardId id);
char            cardType(CardId id);
const char*     cardName(CardId id);
Suit            cardSuit(CardId id);
int             cardRank(CardId id);
bool            cardIsFire(CardId id);
bool            cardIsThunder(CardId id);
bool            cardIsBlack(CardId id);
bool            cardIsBasic(CardId id);
bool            cardIsTrick(CardId id);
bool            cardIsDelayed(CardId id);
EquipKind       cardEquipKind(CardId id);
CardArtCategory cardArtCategory(CardId id);
const wchar_t*  cardShortWchar(CardId id);
CardColor       cardColor(CardId id);
const char*     cardNameByType(char typeCode);

} // namespace pig
