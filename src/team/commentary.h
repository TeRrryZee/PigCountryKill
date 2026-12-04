#pragma once
#include <random>
#include <string>

#include "core/characters.h"
#include "core/types.h"

namespace pig {

// 修复 B-11：全值语义 std::string，彻底消除临时 string.c_str() 悬垂指针 UB；
// 仅消费独立 commentaryRng，绝不触碰 gameRng / aiPlayerRng / gamblerRng。
class BattleCommentary {
public:
    std::string generate(const GameEvent& ev,
                         PigCharacter actorChar,
                         const std::string& actorLabel,
                         const std::string& targetLabel,
                         std::mt19937_64& commentaryRng) const;

    std::string characterQuote(PigCharacter c, std::mt19937_64& commentaryRng) const;

    static std::string cardDesc(CardId cardId);
};

} // namespace pig
