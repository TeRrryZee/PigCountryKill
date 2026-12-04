#include "core/state_hash.h"

#include <cstring>

namespace pig {

namespace {

constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime  = 1099511628211ULL;

inline void mixBytes(uint64_t& h, const void* data, size_t len) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < len; ++i) {
        h ^= static_cast<uint64_t>(bytes[i]);
        h *= kFnvPrime;
    }
}

inline void mixU64(uint64_t& h, uint64_t v) {
    uint8_t le[8];
    for (int i = 0; i < 8; ++i) {
        le[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFU);
    }
    mixBytes(h, le, sizeof(le));
}

inline void mixI32(uint64_t& h, int32_t v) {
    mixU64(h, static_cast<uint64_t>(static_cast<uint32_t>(v)));
}

inline void mixU8(uint64_t& h, uint8_t v) {
    mixBytes(h, &v, 1);
}

inline void mixBool(uint64_t& h, bool v) {
    mixU8(h, v ? 1U : 0U);
}

inline void mixOptPlayer(uint64_t& h, OptionalPlayerId pid) {
    mixBool(h, pid.has_value());
    mixU8(h, pid.value_or(kNoPlayer));
}

inline void mixDeque(uint64_t& h, const std::deque<CardId>& dq) {
    mixU64(h, static_cast<uint64_t>(dq.size()));
    for (CardId c : dq) mixU8(h, c);
}

} // namespace

uint64_t computeLogicalStateHash(const GameState& state) {
    uint64_t h = kFnvOffset;

    mixU8(h, static_cast<uint8_t>(state.config.mode));
    mixI32(h, state.playerCount);
    mixU64(h, state.nextEventSeq);
    mixI32(h, state.round);
    mixI32(h, state.totalSteps);
    mixU8(h, static_cast<uint8_t>(state.phase));
    mixU8(h, state.currentPlayer);
    mixBool(h, state.drawPhaseEntered);
    mixI32(h, state.pendingDraws);
    mixBool(h, state.skipPlayPhase);
    mixU8(h, static_cast<uint8_t>(state.termination));
    mixBool(h, state.redFirst);
    mixU64(h, static_cast<uint64_t>(state.turnOrderIdx));
    mixU64(h, static_cast<uint64_t>(state.turnOrder.size()));
    for (PlayerId pid : state.turnOrder) mixU8(h, pid);
    for (PlayerId pid : state.redSlots) mixU8(h, pid);
    for (PlayerId pid : state.blueSlots) mixU8(h, pid);

    for (const auto& p : state.players) {
        mixU8(h, p.id);
        mixU8(h, static_cast<uint8_t>(p.identity));
        mixU8(h, static_cast<uint8_t>(p.team));
        mixI32(h, p.teamSlot);
        mixU8(h, static_cast<uint8_t>(p.character));
        mixBool(h, p.alive);
        mixBool(h, p.flipped);
        mixI32(h, p.hp);
        mixI32(h, p.maxHp);
        mixBool(h, p.revealedLoyal);
        mixBool(h, p.revealedRebel);
        mixBool(h, p.markedAntiMp);
        mixI32(h, p.killUsed);
        mixI32(h, p.damageDealt);
        mixI32(h, p.damageTaken);
        mixI32(h, p.skillDraws);
        mixBool(h, p.firstPeach);
        mixI32(h, p.turnCount);
        mixBool(h, p.cannotKill);
        mixBool(h, p.baofojiaoUsed);
        mixBool(h, p.shijiahaoUsed);
        mixBool(h, p.jiaxinUsed);
        mixBool(h, p.qingjiaUsed);
        mixBool(h, p.alarmUsed);
        mixBool(h, p.roundStartDraw);
        mixBool(h, p.wineBuff);
        mixOptPlayer(h, p.chainedWith);
        mixI32(h, p.accumKills);
        mixI32(h, p.accumDamage);
        mixI32(h, p.accumCards);
        mixI32(h, p.accumRounds);
    }

    // 全部 162 张物理牌的 CardLocation 与各区域有序内容
    for (int i = 0; i < DECK_SIZE; ++i) {
        const CardLocation loc = state.zones.locationOf(static_cast<CardId>(i));
        mixU8(h, static_cast<uint8_t>(loc.zone));
        mixOptPlayer(h, loc.owner);
        mixU8(h, loc.slotIndex);
    }
    mixDeque(h, state.zones.drawPile());
    mixDeque(h, state.zones.discardPile());
    for (int pid = 1; pid <= state.playerCount; ++pid) {
        const PlayerId p = static_cast<PlayerId>(pid);
        mixDeque(h, state.zones.hand(p));
        for (uint8_t s = 0; s < kEquipSlotCount; ++s) mixU8(h, state.zones.equipSlot(p, s));
        for (uint8_t s = 0; s < kDelayedSlotCount; ++s) mixU8(h, state.zones.delayedSlot(p, s));
    }
    for (uint8_t s = 0; s < kMaxResolutionSlots; ++s) {
        mixU8(h, state.zones.resolutionSlot(s));
    }

    // 纳入 gameRng 完整内部状态
    const std::string rngStr = serializeRngState(state.gameRng);
    mixU64(h, static_cast<uint64_t>(rngStr.size()));
    mixBytes(h, rngStr.data(), rngStr.size());

    return h;
}

} // namespace pig
