#pragma once
#include <cstdint>
#include "core/game_state.h"

namespace pig {

// 确定性 FNV-1a 64-bit 逻辑状态哈希：
// 覆盖所有玩家状态、162张物理牌位置与容器序列、轮次/阶段/站位/顺序、gameRng 状态与 nextEventSeq
uint64_t computeLogicalStateHash(const GameState& state);

} // namespace pig
