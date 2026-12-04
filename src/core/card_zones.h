#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "core/cards.h"
#include "core/types.h"

namespace pig {

constexpr uint8_t kEquipSlotWeapon  = 0;
constexpr uint8_t kEquipSlotArmor   = 1;
constexpr uint8_t kEquipSlotMountP1 = 2;
constexpr uint8_t kEquipSlotMountM1 = 3;
constexpr uint8_t kEquipSlotCount   = 4;

constexpr uint8_t kDelayedSlotPrimary = 0;
constexpr uint8_t kDelayedSlotCount   = 1; // 预留多槽扩展索引，当前为单槽 slotIndex=0

constexpr uint8_t kMaxResolutionSlots = 16;

enum class CardZoneType : uint8_t {
    DrawPile     = 0, // owner = nullopt, slotIndex = 0
    DiscardPile  = 1, // owner = nullopt, slotIndex = 0
    PlayerHand   = 2, // owner = PlayerId(1..N), slotIndex = 0
    EquipSlot    = 3, // owner = PlayerId(1..N), slotIndex = 0..3
    DelayedSlot  = 4, // owner = PlayerId(1..N), slotIndex = 0
    InResolution = 5  // owner = OptionalPlayerId, slotIndex = 0..15
};

struct CardLocation {
    CardZoneType     zone      = CardZoneType::DrawPile;
    OptionalPlayerId owner     = std::nullopt;
    uint8_t          slotIndex = 0;

    bool operator==(const CardLocation& o) const {
        return zone == o.zone && owner == o.owner && slotIndex == o.slotIndex;
    }
    bool operator!=(const CardLocation& o) const { return !(*this == o); }

    static CardLocation drawPile() {
        return { CardZoneType::DrawPile, std::nullopt, 0 };
    }
    static CardLocation discardPile() {
        return { CardZoneType::DiscardPile, std::nullopt, 0 };
    }
    static CardLocation hand(PlayerId pid) {
        return { CardZoneType::PlayerHand, pid, 0 };
    }
    static CardLocation equip(PlayerId pid, uint8_t slot) {
        return { CardZoneType::EquipSlot, pid, slot };
    }
    static CardLocation delayed(PlayerId pid, uint8_t slot = kDelayedSlotPrimary) {
        return { CardZoneType::DelayedSlot, pid, slot };
    }
    static CardLocation inResolution(OptionalPlayerId owner, uint8_t slot = 0) {
        return { CardZoneType::InResolution, owner, slot };
    }
};

inline uint8_t equipKindToSlot(EquipKind kind) {
    switch (kind) {
        case EquipKind::Weapon:  return kEquipSlotWeapon;
        case EquipKind::Armor:   return kEquipSlotArmor;
        case EquipKind::MountP1: return kEquipSlotMountP1;
        case EquipKind::MountM1: return kEquipSlotMountM1;
        default:                 return kEquipSlotCount;
    }
}

class CardZoneRegistry {
public:
    void initFullDeck(int playerCount);
    void shuffleDrawPile(std::mt19937_64& rng);
    bool reshuffleDiscardIntoDraw(std::mt19937_64& rng);

    // 严格来源位置校验的原子转移接口（失败返回 false 且零状态变更）
    bool moveCard(CardId id, CardLocation expectedFrom, CardLocation dst, std::string* error = nullptr);

    // 复合原子替换单卡槽位（装备区 / 判定区）：若目标槽位非空，原牌自动转入弃牌堆
    bool replaceSingleSlotCard(CardId id, CardLocation expectedFrom, CardLocation slotDst,
                               CardId* outDisplaced = nullptr, std::string* error = nullptr);

    // 从牌堆顶摸 1 张牌到目标位置（牌堆空时自动洗弃牌堆；两堆均空返回 nullopt，绝不凭空造牌）
    std::optional<CardId> drawTopTo(CardLocation dst, std::mt19937_64& rng,
                                    bool* outReshuffled = nullptr, std::string* error = nullptr);

    // 获取一个空闲结算槽索引
    std::optional<uint8_t> allocateResolutionSlot() const;

    // 双向完整性验证：162张物理牌唯一归属 + 槽位与容器双向精确吻合
    bool validateIntegrity(std::string* error = nullptr) const;

    int playerCount() const { return playerCount_; }
    CardLocation locationOf(CardId id) const {
        return isValidCardId(id) ? locations_[id] : CardLocation::drawPile();
    }

    const std::deque<CardId>& drawPile() const { return drawPile_; }
    const std::deque<CardId>& discardPile() const { return discardPile_; }
    const std::deque<CardId>& hand(PlayerId pid) const;
    CardId equipSlot(PlayerId pid, uint8_t slot) const;
    CardId delayedSlot(PlayerId pid, uint8_t slot = kDelayedSlotPrimary) const;
    CardId resolutionSlot(uint8_t slot) const;

    // 仅用于测试构造指定初始牌堆序（必须包含 0..161 完整排列）
    bool setDrawPileOrderForTest(const std::vector<CardId>& orderedDeck);

private:
    bool isValidLocation(const CardLocation& loc) const;
    bool isSingleSlotOccupied(const CardLocation& loc) const;
    bool removeFromContainer(CardId id, const CardLocation& loc);
    void insertIntoContainer(CardId id, const CardLocation& loc);

    int playerCount_ = 0;
    std::deque<CardId> drawPile_;
    std::deque<CardId> discardPile_;
    std::array<std::deque<CardId>, kMaxPlayers + 1> hands_;
    std::array<std::array<CardId, kEquipSlotCount>, kMaxPlayers + 1> equips_{};
    std::array<std::array<CardId, kDelayedSlotCount>, kMaxPlayers + 1> delayeds_{};
    std::array<CardId, kMaxResolutionSlots> resolution_{};
    std::array<CardLocation, DECK_SIZE> locations_{};
};

} // namespace pig
