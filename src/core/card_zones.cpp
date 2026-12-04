#include "core/card_zones.h"

#include <algorithm>
#include <sstream>

namespace pig {

namespace {
const std::deque<CardId> kEmptyHand;
}

void CardZoneRegistry::initFullDeck(int playerCount) {
    playerCount_ = (playerCount < 0) ? 0 : (playerCount > static_cast<int>(kMaxPlayers) ? static_cast<int>(kMaxPlayers) : playerCount);
    drawPile_.clear();
    discardPile_.clear();
    for (auto& h : hands_) h.clear();
    for (auto& eq : equips_) eq.fill(kNoCard);
    for (auto& dl : delayeds_) dl.fill(kNoCard);
    resolution_.fill(kNoCard);

    for (int i = 0; i < DECK_SIZE; ++i) {
        const CardId cid = static_cast<CardId>(i);
        drawPile_.push_back(cid);
        locations_[i] = CardLocation::drawPile();
    }
}

void CardZoneRegistry::shuffleDrawPile(std::mt19937_64& rng) {
    deterministicShuffle(rng, drawPile_);
}

bool CardZoneRegistry::reshuffleDiscardIntoDraw(std::mt19937_64& rng) {
    if (discardPile_.empty()) return false;
    while (!discardPile_.empty()) {
        const CardId c = discardPile_.front();
        discardPile_.pop_front();
        drawPile_.push_back(c);
        locations_[c] = CardLocation::drawPile();
    }
    deterministicShuffle(rng, drawPile_);
    return true;
}

bool CardZoneRegistry::isValidLocation(const CardLocation& loc) const {
    switch (loc.zone) {
        case CardZoneType::DrawPile:
        case CardZoneType::DiscardPile:
            return !loc.owner.has_value() && loc.slotIndex == 0;
        case CardZoneType::PlayerHand:
            return loc.owner.has_value() &&
                   *loc.owner >= 1 && *loc.owner <= static_cast<PlayerId>(playerCount_) &&
                   loc.slotIndex == 0;
        case CardZoneType::EquipSlot:
            return loc.owner.has_value() &&
                   *loc.owner >= 1 && *loc.owner <= static_cast<PlayerId>(playerCount_) &&
                   loc.slotIndex < kEquipSlotCount;
        case CardZoneType::DelayedSlot:
            return loc.owner.has_value() &&
                   *loc.owner >= 1 && *loc.owner <= static_cast<PlayerId>(playerCount_) &&
                   loc.slotIndex < kDelayedSlotCount;
        case CardZoneType::InResolution:
            if (loc.owner.has_value() &&
                (*loc.owner < 1 || *loc.owner > static_cast<PlayerId>(playerCount_))) {
                return false;
            }
            return loc.slotIndex < kMaxResolutionSlots;
    }
    return false;
}

bool CardZoneRegistry::isSingleSlotOccupied(const CardLocation& loc) const {
    switch (loc.zone) {
        case CardZoneType::EquipSlot:
            return equips_[*loc.owner][loc.slotIndex] != kNoCard;
        case CardZoneType::DelayedSlot:
            return delayeds_[*loc.owner][loc.slotIndex] != kNoCard;
        case CardZoneType::InResolution:
            return resolution_[loc.slotIndex] != kNoCard;
        default:
            return false;
    }
}

bool CardZoneRegistry::removeFromContainer(CardId id, const CardLocation& loc) {
    switch (loc.zone) {
        case CardZoneType::DrawPile: {
            auto it = std::find(drawPile_.begin(), drawPile_.end(), id);
            if (it == drawPile_.end()) return false;
            drawPile_.erase(it);
            return true;
        }
        case CardZoneType::DiscardPile: {
            auto it = std::find(discardPile_.begin(), discardPile_.end(), id);
            if (it == discardPile_.end()) return false;
            discardPile_.erase(it);
            return true;
        }
        case CardZoneType::PlayerHand: {
            auto& h = hands_[*loc.owner];
            auto it = std::find(h.begin(), h.end(), id);
            if (it == h.end()) return false;
            h.erase(it);
            return true;
        }
        case CardZoneType::EquipSlot: {
            CardId& slot = equips_[*loc.owner][loc.slotIndex];
            if (slot != id) return false;
            slot = kNoCard;
            return true;
        }
        case CardZoneType::DelayedSlot: {
            CardId& slot = delayeds_[*loc.owner][loc.slotIndex];
            if (slot != id) return false;
            slot = kNoCard;
            return true;
        }
        case CardZoneType::InResolution: {
            CardId& slot = resolution_[loc.slotIndex];
            if (slot != id) return false;
            slot = kNoCard;
            return true;
        }
    }
    return false;
}

void CardZoneRegistry::insertIntoContainer(CardId id, const CardLocation& loc) {
    switch (loc.zone) {
        case CardZoneType::DrawPile:
            drawPile_.push_back(id);
            break;
        case CardZoneType::DiscardPile:
            discardPile_.push_back(id);
            break;
        case CardZoneType::PlayerHand:
            hands_[*loc.owner].push_back(id);
            break;
        case CardZoneType::EquipSlot:
            equips_[*loc.owner][loc.slotIndex] = id;
            break;
        case CardZoneType::DelayedSlot:
            delayeds_[*loc.owner][loc.slotIndex] = id;
            break;
        case CardZoneType::InResolution:
            resolution_[loc.slotIndex] = id;
            break;
    }
}

bool CardZoneRegistry::moveCard(CardId id, CardLocation expectedFrom, CardLocation dst, std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    if (!isValidCardId(id)) return fail("invalid card id");
    if (!isValidLocation(expectedFrom)) return fail("invalid expectedFrom location");
    if (!isValidLocation(dst)) return fail("invalid destination location");
    if (locations_[id] != expectedFrom) return fail("card source location mismatch");
    if (expectedFrom == dst) return true;
    if (isSingleSlotOccupied(dst)) return fail("destination single-card slot is already occupied");

    if (!removeFromContainer(id, expectedFrom)) {
        return fail("card missing from expected source container");
    }
    insertIntoContainer(id, dst);
    locations_[id] = dst;
    return true;
}

bool CardZoneRegistry::replaceSingleSlotCard(CardId id, CardLocation expectedFrom, CardLocation slotDst,
                                             CardId* outDisplaced, std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    if (outDisplaced) *outDisplaced = kNoCard;
    if (!isValidCardId(id)) return fail("invalid card id");
    if (!isValidLocation(expectedFrom)) return fail("invalid expectedFrom location");
    if (!isValidLocation(slotDst)) return fail("invalid slotDst location");
    if (slotDst.zone != CardZoneType::EquipSlot && slotDst.zone != CardZoneType::DelayedSlot) {
        return fail("replaceSingleSlotCard requires EquipSlot or DelayedSlot");
    }
    if (locations_[id] != expectedFrom) return fail("card source location mismatch");
    if (expectedFrom == slotDst) return true;

    CardId existing = kNoCard;
    if (slotDst.zone == CardZoneType::EquipSlot) {
        existing = equips_[*slotDst.owner][slotDst.slotIndex];
    } else {
        existing = delayeds_[*slotDst.owner][slotDst.slotIndex];
    }

    if (existing != kNoCard && locations_[existing] != slotDst) {
        return fail("existing slot occupant location inconsistent");
    }

    if (!removeFromContainer(id, expectedFrom)) {
        return fail("card missing from expectedFrom container");
    }

    if (existing != kNoCard) {
        (void)removeFromContainer(existing, slotDst);
        insertIntoContainer(existing, CardLocation::discardPile());
        locations_[existing] = CardLocation::discardPile();
        if (outDisplaced) *outDisplaced = existing;
    }

    insertIntoContainer(id, slotDst);
    locations_[id] = slotDst;
    return true;
}

std::optional<CardId> CardZoneRegistry::drawTopTo(CardLocation dst, std::mt19937_64& rng,
                                                  bool* outReshuffled, std::string* error) {
    if (outReshuffled) *outReshuffled = false;
    if (!isValidLocation(dst) || isSingleSlotOccupied(dst)) {
        if (error) *error = "invalid or occupied draw destination";
        return std::nullopt;
    }

    if (drawPile_.empty()) {
        if (!reshuffleDiscardIntoDraw(rng)) {
            return std::nullopt;
        }
        if (outReshuffled) *outReshuffled = true;
    }

    const CardId top = drawPile_.front();
    if (!moveCard(top, CardLocation::drawPile(), dst, error)) {
        return std::nullopt;
    }
    return top;
}

std::optional<uint8_t> CardZoneRegistry::allocateResolutionSlot() const {
    for (uint8_t s = 0; s < kMaxResolutionSlots; ++s) {
        if (resolution_[s] == kNoCard) return s;
    }
    return std::nullopt;
}

const std::deque<CardId>& CardZoneRegistry::hand(PlayerId pid) const {
    if (pid < 1 || pid > static_cast<PlayerId>(playerCount_)) return kEmptyHand;
    return hands_[pid];
}

CardId CardZoneRegistry::equipSlot(PlayerId pid, uint8_t slot) const {
    if (pid < 1 || pid > static_cast<PlayerId>(playerCount_) || slot >= kEquipSlotCount) return kNoCard;
    return equips_[pid][slot];
}

CardId CardZoneRegistry::delayedSlot(PlayerId pid, uint8_t slot) const {
    if (pid < 1 || pid > static_cast<PlayerId>(playerCount_) || slot >= kDelayedSlotCount) return kNoCard;
    return delayeds_[pid][slot];
}

CardId CardZoneRegistry::resolutionSlot(uint8_t slot) const {
    if (slot >= kMaxResolutionSlots) return kNoCard;
    return resolution_[slot];
}

bool CardZoneRegistry::setDrawPileOrderForTest(const std::vector<CardId>& orderedDeck) {
    if (static_cast<int>(orderedDeck.size()) != DECK_SIZE) return false;
    std::array<bool, DECK_SIZE> seen{};
    for (CardId c : orderedDeck) {
        if (!isValidCardId(c) || seen[c]) return false;
        seen[c] = true;
    }
    initFullDeck(playerCount_);
    drawPile_.clear();
    for (CardId c : orderedDeck) {
        drawPile_.push_back(c);
        locations_[c] = CardLocation::drawPile();
    }
    return true;
}

bool CardZoneRegistry::validateIntegrity(std::string* error) const {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    std::array<int, DECK_SIZE> seen{};
    auto record = [&](CardId id, const CardLocation& containerLoc, const char* desc) -> bool {
        if (!isValidCardId(id)) {
            return fail(std::string("invalid card id in ") + desc);
        }
        seen[id]++;
        if (seen[id] > 1) {
            return fail("duplicate card id " + std::to_string(id) + " in " + desc);
        }
        if (locations_[id] != containerLoc) {
            return fail("location index mismatch for card " + std::to_string(id) + " in " + desc);
        }
        return true;
    };

    for (CardId c : drawPile_) {
        if (!record(c, CardLocation::drawPile(), "drawPile")) return false;
    }
    for (CardId c : discardPile_) {
        if (!record(c, CardLocation::discardPile(), "discardPile")) return false;
    }
    for (int pid = 1; pid <= playerCount_; ++pid) {
        const PlayerId p = static_cast<PlayerId>(pid);
        for (CardId c : hands_[pid]) {
            if (!record(c, CardLocation::hand(p), "playerHand")) return false;
        }
        for (uint8_t s = 0; s < kEquipSlotCount; ++s) {
            if (equips_[pid][s] != kNoCard) {
                if (!record(equips_[pid][s], CardLocation::equip(p, s), "equipSlot")) return false;
            }
        }
        for (uint8_t s = 0; s < kDelayedSlotCount; ++s) {
            if (delayeds_[pid][s] != kNoCard) {
                if (!record(delayeds_[pid][s], CardLocation::delayed(p, s), "delayedSlot")) return false;
            }
        }
    }
    for (uint8_t s = 0; s < kMaxResolutionSlots; ++s) {
        if (resolution_[s] != kNoCard) {
            const CardId c = resolution_[s];
            if (!isValidCardId(c)) return fail("invalid card id in resolutionSlot");
            const CardLocation& loc = locations_[c];
            if (loc.zone != CardZoneType::InResolution || loc.slotIndex != s) {
                return fail("resolution slot metadata mismatch for card " + std::to_string(c));
            }
            seen[c]++;
            if (seen[c] > 1) return fail("duplicate card in resolutionSlot");
        }
    }

    for (int i = 0; i < DECK_SIZE; ++i) {
        if (seen[i] != 1) {
            return fail("card id " + std::to_string(i) + " count=" + std::to_string(seen[i]));
        }
    }
    if (error) error->clear();
    return true;
}

} // namespace pig
