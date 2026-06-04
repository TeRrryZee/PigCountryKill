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

private:
    std::string cardDesc(unsigned char cardId);
};
