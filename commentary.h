#pragma once
#include <string>
#include "game_engine.h"

// ==================== 战报生成器 ====================
class BattleCommentary {
public:
    // 根据动作信息生成趣味战报文字
    // actorName: 行动角色名
    // targetName: 目标角色名（可为空）
    // cardId: 使用的卡牌ID（0=无）
    // ai: 动作信息
    std::string generate(const char* actorName, const char* targetName,
                         unsigned char cardId, const ActionInfo& ai);

    // 简单事件（无目标、无卡牌）
    std::string event(const char* actorName, const std::string& eventType);

private:
    std::string pickTemplate(const char* actor, const char* target,
                             const char* cardName, const char* actionType);
    std::string cardDesc(unsigned char cardId);
};
