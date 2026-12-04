#include "core/characters.h"

namespace pig {

const CharacterDef CHAR_DEFS[CHAR_COUNT] = {
    { CHAR_NONE,      "pig_default",   "原版猪将", L"原版猪", "初心不改",
      "无技能", "白板纯享版猪将，依靠扎实的牌技与走位制胜。",
      "", "", 4, 0, 0 },
    { CHAR_CUIPI,     "pig_cuipi",     "脆皮猪",   L"脆皮猪", "一碰就碎",
      "脆皮",   "锁定技，你受到的伤害+1；每当你受到伤害后，你摸一张牌（每回合限两次）。",
      "爆金币", "当你死亡时，令杀死你的角色选择一项：弃置所有手牌并失去1点体力，或弃置所有装备区的牌并翻面。",
      4, 2, 1 },
    { CHAR_TIANYU,    "pig_tianyu",    "舔芋猪",   L"舔芋猪", "芋头品鉴师",
      "舔芋",   "出牌阶段，你可以将一张♠牌当【桃】使用；若此牌的牌面点数为奇数，你摸一张牌。",
      "真香",   "锁定技，每回合你使用第一张【桃】时，此桃回复的体力+1。",
      4, 2, 0 },
    { CHAR_QIMO,      "pig_qimo",      "期末猪",   L"期末猪", "一周一学期",
      "抱佛脚", "摸牌阶段，你可以改为摸X+1张牌（X为你已损失体力值），然后本回合结束时需弃置所有♣牌。",
      "崩溃",   "锁定技，你的弃牌阶段需额外弃置一张牌；若你弃置了所有手牌，你回复1点体力。",
      4, 2, 1 },
    { CHAR_DAOYUAN,   "pig_daoyuan",   "导员猪",   L"导员猪", "永远已读不回",
      "收到",   "锁定技，每轮开始时你摸一张牌；你于出牌阶段使用牌无距离限制。",
      "请假条", "出牌阶段限一次，你可以弃置一张♣牌，令一名已受伤角色回复1点体力，然后该角色本回合不能使用【杀】。",
      4, 2, 0 },
    { CHAR_YUQIU,     "pig_yuqiu",     "羽球猪",   L"羽球猪", "又菜又爱玩",
      "扣杀",   "你可以将♦牌当【杀】使用或打出，此【杀】不可被闪避。",
      "下网",   "锁定技，若你于回合内未造成伤害，回合结束时你弃置所有♦牌。",
      4, 2, 1 },
    { CHAR_QINGZHONG, "pig_qingzhong", "轻重猪",   L"轻重猪", "拎不清",
      "轻",     "出牌阶段，你可以弃置一张颜色为红色的♠牌，令一名角色摸两张牌。",
      "重",     "出牌阶段，你可以弃置一张颜色为黑色的♥牌，令一名角色弃置两张牌。",
      4, 2, 0 },
    { CHAR_JIAHAO,    "pig_jiahao",    "嘉豪猪",   L"嘉豪猪", "你叫对了吗",
      "是嘉豪", "每轮限一次，当其他角色使用牌指定你为目标时，你可以展示牌堆顶一张牌，若花色为♥，此牌对你无效。",
      "", "",
      4, 1, 0 },
    { CHAR_JIAXIN,    "pig_jiaxin",    "嘉欣猪",   L"嘉欣猪", "我不是嘉豪",
      "叫错了", "出牌阶段限一次，你可以声明一名角色，选择一项：令其摸一张牌，或令其弃置一张牌。若其为嘉豪猪，改为两项全选。",
      "不是嘉豪", "锁定技，若场上存在存活的嘉豪猪，你视为拥有技能「是嘉豪」。",
      4, 2, 0 },
    { CHAR_KUNKUN,    "pig_kunkun",    "困困猪",   L"困困猪", "电量1%",
      "困了",   "锁定技，准备阶段你翻面；翻面状态下，你不会成为【杀】的目标。",
      "惊醒",   "当其他角色使用锦囊牌指定翻面的你为目标时，你可以弃置一张基本牌，令此牌对你无效并翻回正面。",
      4, 2, 0 },
    { CHAR_EE,        "pig_ee",        "饿饿猪",   L"饿饿猪", "今日第八餐",
      "好饿",   "锁定技，准备阶段你失去1点体力，然后摸两张牌。",
      "干饭",   "你可以将【桃】当【杀】使用，此【杀】若造成伤害，你回复1点体力。",
      5, 2, 1 },
    { CHAR_ZAOBA,     "pig_zaoba",     "早八猪",   L"早八猪", "怨气比鬼重",
      "早八",   "锁定技，游戏开始时你少摸一张牌；从第二轮开始，你每回合出牌阶段第一张造成伤害的【杀】伤害+1。",
      "闹钟",   "出牌阶段限一次，你可以重铸X张牌（X为你已损失体力值）。",
      4, 2, 1 },
    { CHAR_DAGONG,    "pig_dagong",    "打工猪",   L"打工猪", "没得感情的牛马",
      "加班",   "摸牌阶段你可以放弃摸牌，改为获得场上所有体力值大于你的角色各一张手牌。",
      "猝死",   "锁定技，回合结束时若你的手牌数大于体力上限，你失去1点体力。",
      4, 2, 1 },
};

const CharacterDef& charDef(PigCharacter c) {
    const uint8_t idx = static_cast<uint8_t>(c);
    if (idx < CHAR_COUNT) return CHAR_DEFS[idx];
    return CHAR_DEFS[CHAR_NONE];
}

const char*    charName(PigCharacter c)     { return charDef(c).name; }
const wchar_t* charShortW(PigCharacter c)   { return charDef(c).nameW; }
const char*    charTitle(PigCharacter c)    { return charDef(c).title; }
const char*    charAssetKey(PigCharacter c) { return charDef(c).assetKey; }
int            charBaseHp(PigCharacter c)   { return charDef(c).baseHp; }

bool canUseAsType(PigCharacter ch, CardId cardId, char desiredType, bool& undodgeable) {
    undodgeable = false;
    if (!isValidCardId(cardId)) return false;

    if (ch == CHAR_TIANYU && desiredType == 'P' && cardSuit(cardId) == SUIT_SPADE) {
        return true;
    }
    if (ch == CHAR_YUQIU && desiredType == 'K' && cardSuit(cardId) == SUIT_DIAMOND) {
        undodgeable = true;
        return true;
    }
    if (ch == CHAR_EE && desiredType == 'K' && cardType(cardId) == 'P') {
        return true;
    }
    return false;
}

bool hasSuitInHand(const std::deque<CardId>& hand, Suit suit) {
    for (CardId c : hand) {
        if (cardSuit(c) == suit) return true;
    }
    return false;
}

} // namespace pig
