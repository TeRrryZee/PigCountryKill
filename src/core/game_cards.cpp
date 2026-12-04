#include "core/game_engine.h"

#include <algorithm>
#include <cstring>

namespace pig {

namespace {

// RAII 结算牌守卫：确保任何移入 InResolution 的牌在离开作用域时必归入弃牌堆（除非已显式移往它处）
class ResolutionCardGuard {
public:
    ResolutionCardGuard(CardZoneRegistry& zones, CardId cid, CardLocation resLoc)
        : zones_(zones), cid_(cid), resLoc_(resLoc) {}

    void release() { active_ = false; }

    ~ResolutionCardGuard() {
        if (active_ && zones_.locationOf(cid_) == resLoc_) {
            (void)zones_.moveCard(cid_, resLoc_, CardLocation::discardPile());
        }
    }

private:
    CardZoneRegistry& zones_;
    CardId            cid_;
    CardLocation      resLoc_;
    bool              active_ = true;
};

bool hasWeaponEq(const GameState& st, PlayerId pid, const char* name) {
    const CardId wp = st.zones.equipSlot(pid, kEquipSlotWeapon);
    return wp != kNoCard && std::strcmp(cardName(wp), name) == 0;
}

bool hasArmorEq(const GameState& st, PlayerId pid, const char* name) {
    const CardId ar = st.zones.equipSlot(pid, kEquipSlotArmor);
    return ar != kNoCard && std::strcmp(cardName(ar), name) == 0;
}

} // namespace

ActionOutcome GameEngine::executePlayCard(const GameCommand& cmd, std::vector<GameEvent>& events) {
    const PlayerId actor = cmd.actor;
    const CardId cid = cmd.cardId;
    PlayerState& p = state_.player(actor);
    const char nativeType = cardType(cid);
    const char effType = (cmd.asType != 0) ? cmd.asType : nativeType;

    bool undodgeable = false;
    bool eePeachHeal = false;
    if (effType != nativeType) {
        (void)canUseAsType(p.character, cid, effType, undodgeable);
        if (isEe(p.character) && nativeType == 'P' && effType == 'K') {
            eePeachHeal = true;
        }
    } else if (isYuqiu(p.character) && effType == 'K' && cardSuit(cid) == SUIT_DIAMOND) {
        undodgeable = true;
    }

    p.accumCards++;

    // 装备牌与延时牌直接转入对应槽位
    if (effType == 'E') {
        return resolveEquipment(actor, cid, events);
    }
    if (effType == 'L' || effType == 'U' || effType == 'T') {
        const PlayerId target = (effType == 'T') ? actor : *cmd.target;
        return resolveDelayedPlace(actor, target, cid, events);
    }

    // 其余出牌先原子移入 InResolution，RAII 守卫确保 100% 归入弃牌堆
    auto slotOpt = state_.zones.allocateResolutionSlot();
    if (!slotOpt.has_value()) {
        return ActionOutcome::Rejected;
    }
    const CardLocation resLoc = CardLocation::inResolution(actor, *slotOpt);
    if (!state_.zones.moveCard(cid, CardLocation::hand(actor), resLoc)) {
        return ActionOutcome::Rejected;
    }
    ResolutionCardGuard guard(state_.zones, cid, resLoc);

    switch (effType) {
        case 'P': {
            int healAmt = 1;
            if (isTianyu(p.character) && p.firstPeach) {
                healAmt = 2;
                p.firstPeach = false;
                emitEvent(events, EventType::SkillTrigger, actor, actor, cid, 1, "真香",
                          "舔芋猪发动「真香」，首桃额外回复 +1 体力");
            }
            p.hp = (std::min)(p.hp + healAmt, p.maxHp);
            emitEvent(events, EventType::Heal, actor, actor, cid, healAmt,
                      (nativeType != 'P') ? "舔芋" : "",
                      std::string(charName(p.character)) + " 使用桃，回复体力（HP:" +
                      std::to_string(p.hp) + "/" + std::to_string(p.maxHp) + "）");
            if (isTianyu(p.character) && nativeType != 'P' &&
                cardSuit(cid) == SUIT_SPADE && (cardRank(cid) % 2 == 1)) {
                if (auto drawn = drawCardToHand(actor, events); drawn.has_value()) {
                    emitEvent(events, EventType::Draw, actor, std::nullopt, *drawn, 1, "舔芋",
                              "舔芋猪使用奇数♠当桃，额外摸 1 张牌");
                }
            }
            return ActionOutcome::Applied;
        }
        case 'Z':
            p.wineBuff = true;
            emitEvent(events, EventType::WineBuff, actor, actor, cid, 1, "酒",
                      std::string(charName(p.character)) + " 饮酒蓄力，下张杀伤害 +1");
            return ActionOutcome::Applied;

        case 'K':
            p.killUsed++;
            return resolveKill(actor, *cmd.target, cid, undodgeable, eePeachHeal, events);

        case 'F':
            return resolveDuel(actor, *cmd.target, cid, events);

        case 'N':
        case 'W':
            return resolveAreaSpell(actor, effType, cid, events);

        case 'G':
            return resolveDismantle(actor, *cmd.target, cid, events);

        case 'S':
            return resolveSteal(actor, *cmd.target, cid, events);

        case 'Y':
            return resolveGarden(actor, cid, events);

        case 'C':
            return resolveCreateCards(actor, cid, events);

        case 'H':
            return resolveHarvest(actor, cid, events);

        case 'B':
            return resolveBorrowKnife(actor, *cmd.target, cmd.secondaryTarget, cid, events);

        case 'R':
            return resolveFireAttack(actor, *cmd.target, cid, events);

        case 'V':
            return resolveIronChain(actor, *cmd.target, *cmd.secondaryTarget, cid, events);

        default:
            return ActionOutcome::Applied;
    }
}

ActionOutcome GameEngine::resolveEquipment(PlayerId actor, CardId cardId, std::vector<GameEvent>& events) {
    const EquipKind kind = cardEquipKind(cardId);
    const uint8_t slot = equipKindToSlot(kind);
    CardId displaced = kNoCard;
    if (!state_.zones.replaceSingleSlotCard(cardId, CardLocation::hand(actor),
                                            CardLocation::equip(actor, slot), &displaced)) {
        return ActionOutcome::Rejected;
    }

    PlayerState& p = state_.player(actor);
    emitEvent(events, EventType::Equip, actor, actor, cardId, 0, "",
              std::string(charName(p.character)) + " 装备 " + cardName(cardId));

    // 白银狮子：装备时回复 1 点体力
    if (std::strcmp(cardName(cardId), "白银狮子") == 0 && p.hp < p.maxHp) {
        p.hp = (std::min)(p.hp + 1, p.maxHp);
        emitEvent(events, EventType::Heal, actor, actor, cardId, 1, "白银狮子",
                  std::string(charName(p.character)) + " 白银狮子回复 1 点体力");
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveDelayedPlace(PlayerId actor, PlayerId target, CardId cardId,
                                              std::vector<GameEvent>& events) {
    CardId displaced = kNoCard;
    if (!state_.zones.replaceSingleSlotCard(cardId, CardLocation::hand(actor),
                                            CardLocation::delayed(target, kDelayedSlotPrimary), &displaced)) {
        return ActionOutcome::Rejected;
    }
    emitEvent(events, EventType::DelayedPlace, actor, target, cardId, 0, "",
              std::string(charName(state_.player(actor).character)) + " 对 " +
              charName(state_.player(target).character) + " 挂出 " + cardName(cardId));
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveKill(PlayerId actor, PlayerId target, CardId cardId,
                                      bool undodgeable, bool eePeachHeal,
                                      std::vector<GameEvent>& events) {
    PlayerState& ap = state_.player(actor);
    PlayerState& tp = state_.player(target);

    // 经典模式身份暴露更新
    if (state_.config.mode == MatchMode::Classic && ap.identity != ID_MP) {
        if (tp.identity == ID_MP) ap.revealedRebel = true;
        else if (tp.revealedRebel) ap.revealedLoyal = true;
    }

    emitEvent(events, EventType::PlayKill, actor, target, cardId, 0,
              undodgeable ? "扣杀" : (eePeachHeal ? "干饭" : ""),
              std::string(charName(ap.character)) + " 对 " + charName(tp.character) +
              " 使用 " + cardName(cardId) + (undodgeable ? "（不可闪避）" : ""));

    // 指定目标钩子（嘉豪/嘉欣♥无效等）：合法出牌但被抵消，返回 Negated
    if (onTargetingSkills(actor, target, cardId, 'K', events)) {
        return ActionOutcome::Negated;
    }

    const bool ignoreArmor = hasWeaponEq(state_, actor, "青釭剑");
    const bool isFire = cardIsFire(cardId);
    const bool isThunder = cardIsThunder(cardId);
    bool skipDodge = undodgeable || (hasWeaponEq(state_, actor, "朱雀羽扇") && isFire);

    // 寒冰剑：弃 2 牌使目标不可闪
    if (!skipDodge && hasWeaponEq(state_, actor, "寒冰剑") && state_.zones.hand(actor).size() >= 2) {
        for (int k = 0; k < 2; ++k) {
            const CardId dc = state_.zones.hand(actor).front();
            (void)state_.zones.moveCard(dc, CardLocation::hand(actor), CardLocation::discardPile());
        }
        skipDodge = true;
        emitEvent(events, EventType::SkillTrigger, actor, target, cardId, 0, "寒冰剑",
                  "寒冰剑弃 2 牌，目标无法出闪");
    }

    // 防具判定
    bool blocked = false;
    if (!ignoreArmor) {
        if (hasArmorEq(state_, target, "藤甲") && !isFire && !isThunder) {
            blocked = true;
            emitEvent(events, EventType::Dodge, target, actor, kNoCard, 0, "藤甲",
                      std::string(charName(tp.character)) + " 藤甲免疫普通杀");
        } else if (hasArmorEq(state_, target, "仁王盾") && cardIsBlack(cardId)) {
            blocked = true;
            emitEvent(events, EventType::Dodge, target, actor, kNoCard, 0, "仁王盾",
                      std::string(charName(tp.character)) + " 仁王盾无效化黑色杀");
        } else if (hasArmorEq(state_, target, "八卦阵") && !skipDodge) {
            if (auto j = drawJudgeCard(target, events); j.has_value()) {
                if (isRedSuit(cardSuit(*j))) {
                    blocked = true;
                    emitEvent(events, EventType::Dodge, target, actor, *j, 0, "八卦阵",
                              std::string(charName(tp.character)) + " 八卦阵判红，自动闪避");
                }
            }
        }
    }

    // 目标尝试出闪
    bool dodged = false;
    if (!blocked && !skipDodge) {
        ResponseContext ctx{};
        ctx.kind = ResponseKind::Dodge;
        ctx.source = actor;
        ctx.subject = target;
        ctx.triggerCard = cardId;
        ctx.undodgeable = skipDodge;
        if (auto d = askResponseCard(target, ctx, events); d.has_value()) {
            dodged = true;
            emitEvent(events, EventType::Dodge, target, actor, *d, 0, "",
                      std::string(charName(tp.character)) + " 打出【闪】抵消");
        }
    }

    // 贯石斧：杀被闪可弃 2 牌强伤
    if (dodged && !blocked && hasWeaponEq(state_, actor, "贯石斧") && state_.zones.hand(actor).size() >= 2) {
        for (int k = 0; k < 2; ++k) {
            const CardId dc = state_.zones.hand(actor).front();
            (void)state_.zones.moveCard(dc, CardLocation::hand(actor), CardLocation::discardPile());
        }
        dodged = false;
        emitEvent(events, EventType::SkillTrigger, actor, target, cardId, 0, "贯石斧",
                  "贯石斧弃 2 牌强制命中！");
    }

    if (blocked || dodged) {
        return ActionOutcome::Applied;
    }

    int dmg = 1;
    if (ap.wineBuff) {
        dmg += 1;
        ap.wineBuff = false;
    }
    if (hasWeaponEq(state_, actor, "古锭刀") && state_.zones.hand(target).empty()) {
        dmg += 1;
    }
    if (isFire && !ignoreArmor && hasArmorEq(state_, target, "藤甲")) {
        dmg += 1;
    }

    applyDamage(actor, target, dmg, isFire, isThunder, false, events);
    onAfterDamageSkills(actor, target, dmg, eePeachHeal, events);

    // 命中武器特效（仅当目标仍存活且对局未结束）
    if (!state_.isGameOver() && state_.isAlive(target)) {
        if (hasWeaponEq(state_, actor, "麒麟弓")) {
            const CardId m1 = state_.zones.equipSlot(target, kEquipSlotMountP1);
            const CardId m2 = state_.zones.equipSlot(target, kEquipSlotMountM1);
            if (m1 != kNoCard) {
                (void)state_.zones.moveCard(m1, CardLocation::equip(target, kEquipSlotMountP1), CardLocation::discardPile());
                emitEvent(events, EventType::Discard, actor, target, m1, 1, "麒麟弓", "麒麟弓射落 +1 坐骑");
            } else if (m2 != kNoCard) {
                (void)state_.zones.moveCard(m2, CardLocation::equip(target, kEquipSlotMountM1), CardLocation::discardPile());
                emitEvent(events, EventType::Discard, actor, target, m2, 1, "麒麟弓", "麒麟弓射落 -1 坐骑");
            }
        }
        if (hasWeaponEq(state_, actor, "雌雄双股剑") && !state_.zones.hand(target).empty()) {
            const auto& th = state_.zones.hand(target);
            const size_t ri = static_cast<size_t>(randBounded(state_.gameRng, th.size()));
            const CardId dropped = th[ri];
            (void)state_.zones.moveCard(dropped, CardLocation::hand(target), CardLocation::discardPile());
            emitEvent(events, EventType::Discard, actor, target, dropped, 1, "雌雄剑", "雌雄双股剑令目标弃 1 牌");
        }
    }

    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveDuel(PlayerId actor, PlayerId target, CardId cardId,
                                      std::vector<GameEvent>& events) {
    emitEvent(events, EventType::Duel, actor, target, cardId, 0, "",
              std::string(charName(state_.player(actor).character)) + " 向 " +
              charName(state_.player(target).character) + " 发起决斗！");

    if (onTargetingSkills(actor, target, cardId, 'F', events)) return ActionOutcome::Negated;
    if (askWuxieChain(actor, target, cardId, true, events)) return ActionOutcome::Negated;

    int roundGuard = 0;
    while (!state_.isGameOver() && state_.isAlive(actor) && state_.isAlive(target) && roundGuard < 40) {
        roundGuard++;
        ResponseContext ctxB{ ResponseKind::DuelKill, actor, target, cardId, false, false };
        if (!askResponseCard(target, ctxB, events).has_value()) {
            applyDamage(actor, target, 1, false, false, false, events);
            return ActionOutcome::Applied;
        }
        ResponseContext ctxA{ ResponseKind::DuelKill, target, actor, cardId, false, false };
        if (!askResponseCard(actor, ctxA, events).has_value()) {
            applyDamage(target, actor, 1, false, false, false, events);
            return ActionOutcome::Applied;
        }
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveAreaSpell(PlayerId actor, char typeCode, CardId cardId,
                                           std::vector<GameEvent>& events) {
    const char* name = (typeCode == 'N') ? "南蛮入侵" : "万箭齐发";
    emitEvent(events, EventType::AreaSpell, actor, std::nullopt, cardId, 0, "",
              std::string(charName(state_.player(actor).character)) + " 释放 " + name + "！");

    PlayerId cur = static_cast<PlayerId>((actor % state_.playerCount) + 1);
    for (int cnt = 0; cnt < state_.playerCount - 1 && !state_.isGameOver(); ++cnt) {
        if (state_.isAlive(cur)) {
            // 5v5 团战沿用既有规则：AOE 跳过队友；经典模式全场受波及并标记 isFriendlySplash
            const bool sameTeamSkip = (state_.config.mode == MatchMode::TeamBattle && isAlly(state_, actor, cur));
            if (!sameTeamSkip) {
                if (!onTargetingSkills(actor, cur, cardId, typeCode, events) &&
                    !askWuxieChain(actor, cur, cardId, true, events)) {
                    bool avoided = false;
                    if (typeCode == 'W' && hasArmorEq(state_, cur, "八卦阵")) {
                        if (auto j = drawJudgeCard(cur, events); j.has_value() && isRedSuit(cardSuit(*j))) {
                            avoided = true;
                        }
                    }
                    if (!avoided) {
                        ResponseContext ctx{};
                        ctx.kind = (typeCode == 'N') ? ResponseKind::AoeKill : ResponseKind::AoeDodge;
                        ctx.source = actor;
                        ctx.subject = cur;
                        ctx.triggerCard = cardId;
                        avoided = askResponseCard(cur, ctx, events).has_value();
                    }
                    if (!avoided) {
                        const bool friendlySplash = isAlly(state_, actor, cur);
                        applyDamage(actor, cur, 1, false, false, friendlySplash, events);
                        if (state_.config.mode == MatchMode::Classic &&
                            state_.player(actor).identity == ID_MP &&
                            state_.isAlive(cur) &&
                            !state_.player(cur).revealedLoyal && !state_.player(cur).revealedRebel &&
                            state_.player(cur).identity != ID_NJ) {
                            state_.player(cur).markedAntiMp = true;
                        }
                    }
                }
            }
        }
        cur = static_cast<PlayerId>((cur % state_.playerCount) + 1);
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveDismantle(PlayerId actor, PlayerId target, CardId cardId,
                                           std::vector<GameEvent>& events) {
    emitEvent(events, EventType::Dismantle, actor, target, cardId, 0, "",
              std::string(charName(state_.player(actor).character)) + " 对 " +
              charName(state_.player(target).character) + " 使用过河拆桥");

    if (onTargetingSkills(actor, target, cardId, 'G', events)) return ActionOutcome::Negated;
    if (askWuxieChain(actor, target, cardId, true, events)) return ActionOutcome::Negated;

    for (uint8_t s = 0; s < kEquipSlotCount; ++s) {
        const CardId eq = state_.zones.equipSlot(target, s);
        if (eq != kNoCard) {
            (void)state_.zones.moveCard(eq, CardLocation::equip(target, s), CardLocation::discardPile());
            emitEvent(events, EventType::Discard, actor, target, eq, 1, "拆装备",
                      std::string("拆掉 ") + charName(state_.player(target).character) + " 的 " + cardName(eq));
            return ActionOutcome::Applied;
        }
    }
    const CardId dl = state_.zones.delayedSlot(target, kDelayedSlotPrimary);
    if (dl != kNoCard) {
        (void)state_.zones.moveCard(dl, CardLocation::delayed(target, kDelayedSlotPrimary), CardLocation::discardPile());
        return ActionOutcome::Applied;
    }
    if (!state_.zones.hand(target).empty()) {
        const auto& th = state_.zones.hand(target);
        const size_t ri = static_cast<size_t>(randBounded(state_.gameRng, th.size()));
        const CardId dropped = th[ri];
        (void)state_.zones.moveCard(dropped, CardLocation::hand(target), CardLocation::discardPile());
        emitEvent(events, EventType::Discard, actor, target, dropped, 1, "拆手牌",
                  std::string("拆掉 ") + charName(state_.player(target).character) + " 的手牌");
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveSteal(PlayerId actor, PlayerId target, CardId cardId,
                                       std::vector<GameEvent>& events) {
    emitEvent(events, EventType::Steal, actor, target, cardId, 0, "",
              std::string(charName(state_.player(actor).character)) + " 对 " +
              charName(state_.player(target).character) + " 使用顺手牵羊");

    if (onTargetingSkills(actor, target, cardId, 'S', events)) return ActionOutcome::Negated;
    if (askWuxieChain(actor, target, cardId, true, events)) return ActionOutcome::Negated;

    if (!state_.zones.hand(target).empty()) {
        const auto& th = state_.zones.hand(target);
        const size_t ri = static_cast<size_t>(randBounded(state_.gameRng, th.size()));
        const CardId stolen = th[ri];
        (void)state_.zones.moveCard(stolen, CardLocation::hand(target), CardLocation::hand(actor));
        emitEvent(events, EventType::Draw, actor, target, stolen, 1, "顺手",
                  std::string(charName(state_.player(actor).character)) + " 顺走 1 张牌");
        return ActionOutcome::Applied;
    }
    for (uint8_t s = 0; s < kEquipSlotCount; ++s) {
        const CardId eq = state_.zones.equipSlot(target, s);
        if (eq != kNoCard) {
            (void)state_.zones.moveCard(eq, CardLocation::equip(target, s), CardLocation::hand(actor));
            return ActionOutcome::Applied;
        }
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveGarden(PlayerId actor, CardId cardId, std::vector<GameEvent>& events) {
    emitEvent(events, EventType::Garden, actor, std::nullopt, cardId, 0, "",
              std::string(charName(state_.player(actor).character)) + " 发动桃园结义");
    if (askWuxieChain(actor, actor, cardId, false, events)) return ActionOutcome::Negated;

    for (int i = 1; i <= state_.playerCount; ++i) {
        const PlayerId pid = static_cast<PlayerId>(i);
        if (state_.isAlive(pid)) {
            PlayerState& tp = state_.player(pid);
            if (tp.hp < tp.maxHp) {
                tp.hp++;
                emitEvent(events, EventType::Heal, actor, pid, cardId, 1, "桃园",
                          std::string(charName(tp.character)) + " 回复 1 点体力");
            }
        }
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveCreateCards(PlayerId actor, CardId cardId, std::vector<GameEvent>& events) {
    emitEvent(events, EventType::Draw, actor, actor, cardId, 2, "无中生有",
              std::string(charName(state_.player(actor).character)) + " 使用无中生有");
    if (askWuxieChain(actor, actor, cardId, false, events)) return ActionOutcome::Negated;
    (void)drawCardToHand(actor, events);
    (void)drawCardToHand(actor, events);
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveHarvest(PlayerId actor, CardId cardId, std::vector<GameEvent>& events) {
    emitEvent(events, EventType::Draw, actor, std::nullopt, cardId, 1, "五谷丰登",
              std::string(charName(state_.player(actor).character)) + " 发动五谷丰登，全体摸 1 张");
    for (int i = 1; i <= state_.playerCount; ++i) {
        const PlayerId pid = static_cast<PlayerId>(i);
        if (state_.isAlive(pid)) (void)drawCardToHand(pid, events);
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveBorrowKnife(PlayerId actor, PlayerId target, OptionalPlayerId victimOpt,
                                             CardId cardId, std::vector<GameEvent>& events) {
    emitEvent(events, EventType::Duel, actor, target, cardId, 0, "借刀杀人",
              std::string(charName(state_.player(actor).character)) + " 对 " +
              charName(state_.player(target).character) + " 使用借刀杀人");

    if (onTargetingSkills(actor, target, cardId, 'B', events)) return ActionOutcome::Negated;
    if (askWuxieChain(actor, target, cardId, true, events)) return ActionOutcome::Negated;

    PlayerId victim = victimOpt.value_or(kNoPlayer);
    if (victim == kNoPlayer || !state_.isAlive(victim) || victim == target) {
        for (int i = 1; i <= state_.playerCount; ++i) {
            const PlayerId cand = static_cast<PlayerId>(i);
            if (cand != target && cand != actor && state_.isAlive(cand)) {
                victim = cand;
                break;
            }
        }
    }

    bool attacked = false;
    if (victim != kNoPlayer && state_.isAlive(victim)) {
        ResponseContext ctx{ ResponseKind::DuelKill, actor, target, cardId, false, false };
        if (auto kCard = askResponseCard(target, ctx, events); kCard.has_value()) {
            attacked = true;
            ResponseContext dCtx{ ResponseKind::Dodge, target, victim, *kCard, false, false };
            if (!askResponseCard(victim, dCtx, events).has_value()) {
                applyDamage(target, victim, 1, false, false, isAlly(state_, target, victim), events);
            }
        }
    }
    if (!attacked) {
        const CardId wp = state_.zones.equipSlot(target, kEquipSlotWeapon);
        if (wp != kNoCard) {
            (void)state_.zones.moveCard(wp, CardLocation::equip(target, kEquipSlotWeapon), CardLocation::hand(actor));
            emitEvent(events, EventType::Steal, actor, target, wp, 1, "夺兵",
                      std::string(charName(state_.player(actor).character)) + " 收缴武器 " + cardName(wp));
        }
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveFireAttack(PlayerId actor, PlayerId target, CardId cardId,
                                            std::vector<GameEvent>& events) {
    emitEvent(events, EventType::FireAttack, actor, target, cardId, 0, "火攻",
              std::string(charName(state_.player(actor).character)) + " 对 " +
              charName(state_.player(target).character) + " 发动火攻");

    if (onTargetingSkills(actor, target, cardId, 'R', events)) return ActionOutcome::Negated;
    if (askWuxieChain(actor, target, cardId, true, events)) return ActionOutcome::Negated;

    const auto& th = state_.zones.hand(target);
    if (th.empty()) return ActionOutcome::Applied;

    const size_t pickIdx = static_cast<size_t>(randBounded(state_.gameRng, th.size()));
    const Suit shownSuit = cardSuit(th[pickIdx]);

    // 若施法者手牌有同花色，弃1张造成1点火焰伤害；否则目标弃该花色手牌
    CardId matchInActor = kNoCard;
    for (CardId ac : state_.zones.hand(actor)) {
        if (cardSuit(ac) == shownSuit) {
            matchInActor = ac;
            break;
        }
    }
    if (matchInActor != kNoCard) {
        (void)state_.zones.moveCard(matchInActor, CardLocation::hand(actor), CardLocation::discardPile());
        applyDamage(actor, target, 1, true, false, false, events);
    } else {
        std::vector<CardId> toDrop;
        for (CardId tc : state_.zones.hand(target)) {
            if (cardSuit(tc) == shownSuit) toDrop.push_back(tc);
        }
        for (CardId dc : toDrop) {
            (void)state_.zones.moveCard(dc, CardLocation::hand(target), CardLocation::discardPile());
        }
        if (!toDrop.empty()) {
            emitEvent(events, EventType::Discard, actor, target, kNoCard, static_cast<int>(toDrop.size()), "火攻",
                      std::string(charName(state_.player(target).character)) + " 弃置 " +
                      std::to_string(toDrop.size()) + " 张同花色牌");
        }
    }
    return ActionOutcome::Applied;
}

ActionOutcome GameEngine::resolveIronChain(PlayerId actor, PlayerId target1, PlayerId target2,
                                           CardId cardId, std::vector<GameEvent>& events) {
    emitEvent(events, EventType::ChainLink, actor, target1, cardId, 0, "铁索连环",
              std::string(charName(state_.player(actor).character)) + " 铁索连环锁定 " +
              charName(state_.player(target1).character) + " 与 " +
              charName(state_.player(target2).character));

    // 先断开旧连锁再建新连锁
    auto unlink = [&](PlayerId pid) {
        auto& p = state_.player(pid);
        if (p.chainedWith.has_value() && state_.isValidPlayer(*p.chainedWith)) {
            state_.player(*p.chainedWith).chainedWith = std::nullopt;
        }
        p.chainedWith = std::nullopt;
    };
    unlink(target1);
    unlink(target2);
    state_.player(target1).chainedWith = target2;
    state_.player(target2).chainedWith = target1;
    return ActionOutcome::Applied;
}

void GameEngine::processDelayedJudgements(PlayerId pid, std::vector<GameEvent>& events) {
    const CardId dc = state_.zones.delayedSlot(pid, kDelayedSlotPrimary);
    if (dc == kNoCard) return;

    auto slotOpt = state_.zones.allocateResolutionSlot();
    if (!slotOpt.has_value()) return;
    const CardLocation resLoc = CardLocation::inResolution(pid, *slotOpt);
    if (!state_.zones.moveCard(dc, CardLocation::delayed(pid, kDelayedSlotPrimary), resLoc)) return;

    const char dt = cardType(dc);
    const bool negated = askWuxieChain(pid, pid, dc, true, events);
    if (negated) {
        if (dt == 'T') {
            // 闪电被无懈后继续传给下一家
            const PlayerId next = nextAliveClassic(pid);
            if (next != kNoPlayer && next != pid) {
                (void)state_.zones.replaceSingleSlotCard(dc, resLoc, CardLocation::delayed(next, kDelayedSlotPrimary));
                return;
            }
        }
        (void)state_.zones.moveCard(dc, resLoc, CardLocation::discardPile());
        return;
    }

    auto judge = drawJudgeCard(pid, events);
    if (!judge.has_value()) {
        (void)state_.zones.moveCard(dc, resLoc, CardLocation::discardPile());
        return;
    }

    const Suit js = cardSuit(*judge);
    const int jr = cardRank(*judge);
    if (dt == 'L') {
        (void)state_.zones.moveCard(dc, resLoc, CardLocation::discardPile());
        if (js != SUIT_HEART) {
            state_.skipPlayPhase = true;
            emitEvent(events, EventType::DelayedJudge, pid, pid, *judge, 0, "乐不思蜀",
                      std::string(charName(state_.player(pid).character)) + " 乐不思蜀生效，跳过出牌阶段");
        } else {
            emitEvent(events, EventType::DelayedJudge, pid, pid, *judge, 0, "乐不思蜀",
                      "乐不思蜀判定红桃失效");
        }
    } else if (dt == 'U') {
        (void)state_.zones.moveCard(dc, resLoc, CardLocation::discardPile());
        if (js != SUIT_CLUB) {
            state_.pendingDraws = 0; // 修复 B-06：兵粮寸断跳过摸牌阶段
            emitEvent(events, EventType::DelayedJudge, pid, pid, *judge, 0, "兵粮寸断",
                      std::string(charName(state_.player(pid).character)) + " 兵粮寸断生效，跳过摸牌阶段");
        } else {
            emitEvent(events, EventType::DelayedJudge, pid, pid, *judge, 0, "兵粮寸断",
                      "兵粮寸断判定梅花失效");
        }
    } else if (dt == 'T') {
        if (js == SUIT_SPADE && jr >= 2 && jr <= 9) {
            (void)state_.zones.moveCard(dc, resLoc, CardLocation::discardPile());
            emitEvent(events, EventType::DelayedJudge, std::nullopt, pid, *judge, 3, "闪电",
                      std::string(charName(state_.player(pid).character)) + " 遭天雷劈中，受 3 点雷电伤害！");
            applyDamage(std::nullopt, pid, 3, false, true, false, events);
        } else {
            const PlayerId next = nextAliveClassic(pid);
            if (next != kNoPlayer && next != pid) {
                (void)state_.zones.replaceSingleSlotCard(dc, resLoc, CardLocation::delayed(next, kDelayedSlotPrimary));
                emitEvent(events, EventType::DelayedJudge, pid, next, *judge, 0, "闪电",
                          "闪电判定安全，传递至下一家");
            } else {
                (void)state_.zones.moveCard(dc, resLoc, CardLocation::discardPile());
            }
        }
    } else {
        (void)state_.zones.moveCard(dc, resLoc, CardLocation::discardPile());
    }
}

} // namespace pig
