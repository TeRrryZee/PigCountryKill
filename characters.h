#pragma once
#include <deque>
#include "cards.h"

// ==================== 角色枚举 ====================
enum PigCharacter : unsigned char {
    CHAR_NONE = 0,      // 原版角色（无技能）
    CHAR_CUIPI,         // 脆皮猪
    CHAR_TIANYU,        // 舔芋猪
    CHAR_QIMO,          // 期末猪
    CHAR_DAOYUAN,       // 导员猪
    CHAR_YUQIU,         // 羽球猪
    CHAR_QINGZHONG,     // 轻重猪
    CHAR_JIAHAO,        // 嘉豪猪
    CHAR_JIAXIN,        // 嘉欣猪
    CHAR_KUNKUN,        // 困困猪
    CHAR_EE,            // 饿饿猪
    CHAR_ZAOBA,         // 早八猪
    CHAR_DAGONG,        // 打工猪
    CHAR_COUNT = 13,
    CHAR_STAT_COUNT = CHAR_COUNT - 1  // 可玩角色数量（不含CHAR_NONE），用于胜率统计
};

inline const char* charName(PigCharacter c) {
    switch (c) {
        case CHAR_CUIPI:     return "脆皮猪";
        case CHAR_TIANYU:    return "舔芋猪";
        case CHAR_QIMO:      return "期末猪";
        case CHAR_DAOYUAN:   return "导员猪";
        case CHAR_YUQIU:     return "羽球猪";
        case CHAR_QINGZHONG: return "轻重猪";
        case CHAR_JIAHAO:    return "嘉豪猪";
        case CHAR_JIAXIN:    return "嘉欣猪";
        case CHAR_KUNKUN:    return "困困猪";
        case CHAR_EE:        return "饿饿猪";
        case CHAR_ZAOBA:     return "早八猪";
        case CHAR_DAGONG:    return "打工猪";
        default:             return "猪将";
    }
}

inline const wchar_t* charShortW(PigCharacter c) {
    switch (c) {
        case CHAR_CUIPI:     return L"脆皮猪";
        case CHAR_TIANYU:    return L"舔芋猪";
        case CHAR_QIMO:      return L"期末猪";
        case CHAR_DAOYUAN:   return L"导员猪";
        case CHAR_YUQIU:     return L"羽球猪";
        case CHAR_QINGZHONG: return L"轻重猪";
        case CHAR_JIAHAO:    return L"嘉豪猪";
        case CHAR_JIAXIN:    return L"嘉欣猪";
        case CHAR_KUNKUN:    return L"困困猪";
        case CHAR_EE:        return L"饿饿猪";
        case CHAR_ZAOBA:     return L"早八猪";
        case CHAR_DAGONG:    return L"打工猪";
        default:             return L"猪将";
    }
}

inline const char* charTitle(PigCharacter c) {
    switch (c) {
        case CHAR_CUIPI:     return "一碰就碎";
        case CHAR_TIANYU:    return "芋头品鉴师";
        case CHAR_QIMO:      return "一周一学期";
        case CHAR_DAOYUAN:   return "永远已读不回";
        case CHAR_YUQIU:     return "又菜又爱玩";
        case CHAR_QINGZHONG: return "拎不清";
        case CHAR_JIAHAO:    return "你叫对了吗";
        case CHAR_JIAXIN:    return "我不是嘉豪";
        case CHAR_KUNKUN:    return "电量1%";
        case CHAR_EE:        return "今日第八餐";
        case CHAR_ZAOBA:     return "怨气比鬼重";
        case CHAR_DAGONG:    return "没得感情的牛马";
        default:             return "";
    }
}

inline int charBaseHp(PigCharacter c) {
    switch (c) {
        case CHAR_CUIPI:     return 4;  // 第一次+2, 第二次-1
        case CHAR_TIANYU:    return 4;  // 第一次-1, 第二次+1
        case CHAR_QIMO:      return 4;  // 第一次+2, 第二次-1
        case CHAR_DAOYUAN:   return 4;  // 第一次-1, 第二次+1
        case CHAR_YUQIU:     return 4;
        case CHAR_QINGZHONG: return 4;  // 第一次-1, 第二次+1
        case CHAR_JIAHAO:    return 4;
        case CHAR_JIAXIN:    return 4;
        case CHAR_KUNKUN:    return 4;  // 第一次-1, 第二次+1
        case CHAR_EE:        return 5;  // v1.72: +1
        case CHAR_ZAOBA:     return 4;
        case CHAR_DAGONG:    return 4;  // 第一次-1, 第二次+1
        default:             return 4;
    }
}

// ==================== 技能事件枚举 ====================
enum SkillEventType : unsigned char {
    SKILL_ON_ROUND_START,       // 每轮开始时
    SKILL_ON_TURN_START,        // 回合开始时（PHASE_START）
    SKILL_ON_DRAW_PHASE,        // 摸牌阶段（可修改摸牌数或跳过）
    SKILL_ON_PLAY_PHASE,        // 出牌阶段（主动技能）
    SKILL_ON_TARGETING,         // 成为目标时
    SKILL_BEFORE_DAMAGE,        // 伤害计算前（修改值）
    SKILL_AFTER_DAMAGE,         // 伤害结算后
    SKILL_ON_DYING,             // 死亡时
    SKILL_ON_TURN_END,          // 回合结束时
    SKILL_ON_DISTANCE_CHECK,    // 距离计算时
    SKILL_CAN_USE_AS,           // 卡牌类型转换查询
    SKILL_ON_HEAL,              // 回复体力时
};

// 平衡版本号：每次调整角色数据+1，自动清空旧胜率
constexpr int BALANCE_VERSION = 4;  // v1.72: 饿饿猪血量+1

// ==================== 角色定义 ====================
struct CharacterDef {
    PigCharacter id;
    const char* name;
    const char* title;
    const char* skill1Name = "";
    const char* skill1Desc = "";
    const char* skill2Name = "";
    const char* skill2Desc = "";
    int baseHp = 4;
};

extern const CharacterDef CHAR_DEFS[13];

// ==================== 便捷检查 ====================
// (forward declarations — actual definitions would be bulky here,
//  but we inline for simplicity since they're just comparisons)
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

// ==================== 调度函数声明（实现在 characters.cpp） ====================
class GameEngine;

// 主调度：返回 true 表示技能修改了游戏状态
bool dispatchSkillEvent(GameEngine& engine, SkillEventType event,
    int playerId, int targetId, unsigned char cardId, int& outValue);

// 卡牌转换查询
bool canUseAsType(int pid, PigCharacter ch, unsigned char cardId, char desiredType, bool& undodgeable);

// 花色辅助（实现在 cards.h）

// 检查手牌中是否有指定花色的牌
bool hasSuitInHand(const std::deque<unsigned char>& hand, Suit suit);
