#include "core/game_engine.h"

#include <algorithm>
#include <vector>

namespace pig {

void GameEngine::onRoundStartSkills(std::vector<GameEvent>& events) {
    (void)events;
    for (auto& p : state_.players) {
        p.roundStartDraw = false;
        p.shijiahaoUsed = false;
    }
}

void GameEngine::onTurnStartSkills(PlayerId pid, std::vector<GameEvent>& events) {
    PlayerState& p = state_.player(pid);
    p.killUsed = 0;
    p.damageDealt = 0;
    p.damageTaken = 0;
    p.skillDraws = 0;
    p.firstPeach = true;
    p.cannotKill = false;
    p.baofojiaoUsed = false;
    p.jiaxinUsed = false;
    p.qingjiaUsed = false;
    p.alarmUsed = false;
    p.turnCount++;
    p.accumRounds++;

    // 导员猪「收到」：每轮开始时摸 1 张牌
    if (isDaoyuan(p.character) && !p.roundStartDraw) {
        p.roundStartDraw = true;
        if (auto c = drawCardToHand(pid, events); c.has_value()) {
            emitEvent(events, EventType::SkillTrigger, pid, std::nullopt, *c, 1, "收到",
                      "导员猪发动「收到」，摸 1 张牌");
        }
    }

    // 困困猪「困了」：准备阶段翻面，免成杀目标
    if (isKunkun(p.character) && !p.flipped) {
        p.flipped = true;
        emitEvent(events, EventType::SkillTrigger, pid, pid, kNoCard, 0, "困了",
                  "困困猪翻面打盹，免疫【杀】指定");
    }

    // 饿饿猪「好饿」：准备阶段无来源失去 1 点体力并摸 2 张牌
    if (isEe(p.character)) {
        emitEvent(events, EventType::SkillTrigger, pid, pid, kNoCard, 1, "好饿",
                  "饿饿猪发动「好饿」，失去 1 点体力并摸 2 张牌");
        (void)drawCardToHand(pid, events);
        (void)drawCardToHand(pid, events);
        loseHp(pid, 1, std::nullopt, events);
    }
}

void GameEngine::onDrawPhaseSkills(PlayerId pid, int& drawCount, std::vector<GameEvent>& events) {
    PlayerState& p = state_.player(pid);

    // 期末猪「抱佛脚」：已损体力 >= 1 时改为摸 X+1 张（损血更多更赚）
    if (isQimo(p.character) && !p.baofojiaoUsed) {
        const int lost = p.maxHp - p.hp;
        if (lost >= 2) {
            drawCount = lost + 1;
            p.baofojiaoUsed = true;
            emitEvent(events, EventType::SkillTrigger, pid, pid, kNoCard, drawCount, "抱佛脚",
                      "期末猪发动「抱佛脚」，摸 " + std::to_string(drawCount) + " 张牌");
        }
    }

    // 打工猪「加班」：放弃摸牌，改为从场上所有体力值大于己方者各获得 1 张手牌（仅触发一次，修复 B-05）
    if (isDagong(p.character)) {
        std::vector<PlayerId> targets;
        for (int i = 1; i <= state_.playerCount; ++i) {
            const PlayerId other = static_cast<PlayerId>(i);
            if (other != pid && state_.isAlive(other) &&
                state_.player(other).hp > p.hp && !state_.zones.hand(other).empty()) {
                targets.push_back(other);
            }
        }
        if (targets.size() >= 2) {
            drawCount = 0; // 真正跳过正常摸牌
            for (PlayerId other : targets) {
                const auto& oh = state_.zones.hand(other);
                if (oh.empty()) continue;
                const size_t ri = static_cast<size_t>(randBounded(state_.gameRng, oh.size()));
                const CardId stolen = oh[ri];
                (void)state_.zones.moveCard(stolen, CardLocation::hand(other), CardLocation::hand(pid));
                emitEvent(events, EventType::SkillTrigger, pid, other, stolen, 1, "加班",
                          "打工猪发动「加班」，从 " + std::string(charName(state_.player(other).character)) + " 获得 1 张牌");
            }
        }
    }
}

bool GameEngine::onTargetingSkills(OptionalPlayerId from, PlayerId to, CardId cardId, char effectiveType,
                                   std::vector<GameEvent>& events) {
    if (!state_.isAlive(to)) return false;
    PlayerState& tp = state_.player(to);

    // 嘉豪猪「是嘉豪」与嘉欣猪「不是嘉豪」：走 drawJudgeCard（修复 B-02，绝不调 buildDeck）
    bool hasShijiahao = isJiahao(tp.character);
    if (!hasShijiahao && isJiaxin(tp.character)) {
        for (const auto& pl : state_.players) {
            if (pl.alive && isJiahao(pl.character)) {
                hasShijiahao = true;
                break;
            }
        }
    }
    if (hasShijiahao && !tp.shijiahaoUsed && (!from.has_value() || *from != to)) {
        tp.shijiahaoUsed = true;
        if (auto top = drawJudgeCard(to, events); top.has_value()) {
            const char* tag = isJiahao(tp.character) ? "是嘉豪" : "不是嘉豪";
            if (cardSuit(*top) == SUIT_HEART) {
                emitEvent(events, EventType::SkillTrigger, to, from, *top, 0, tag,
                          std::string(charName(tp.character)) + " 发动「" + tag + "」展示红桃，此牌无效！");
                return true;
            }
            emitEvent(events, EventType::SkillTrigger, to, from, *top, 0, tag,
                      std::string(charName(tp.character)) + " 发动「" + tag + "」展示非红桃");
        }
    }

    // 困困猪「惊醒」：翻面状态下被锦囊指定，可弃基本牌令其无效并翻回正面
    if (isKunkun(tp.character) && tp.flipped &&
        (effectiveType == 'F' || effectiveType == 'G' || effectiveType == 'S' ||
         effectiveType == 'N' || effectiveType == 'W' || effectiveType == 'B' || effectiveType == 'R')) {
        ResponseContext ctx{ ResponseKind::KunkunWake, from, to, cardId, false, false };
        if (auto basic = askResponseCard(to, ctx, events); basic.has_value()) {
            tp.flipped = false;
            emitEvent(events, EventType::SkillTrigger, to, from, *basic, 0, "惊醒",
                      "困困猪发动「惊醒」，弃置基本牌免疫锦囊并翻回正面！");
            return true;
        }
    }

    return false;
}

void GameEngine::onBeforeDamageSkills(OptionalPlayerId from, PlayerId to, int& dmg,
                                      std::vector<GameEvent>& events) {
    // 严格校验无来源伤害（修复 B-10）
    if (from.has_value() && state_.isValidPlayer(*from)) {
        const PlayerState& fp = state_.player(*from);
        // 早八猪「早八」：第 2 轮起每回合首次造成伤害 +1
        if (isZaoba(fp.character) && fp.turnCount >= 2 && fp.damageDealt == 0) {
            dmg += 1;
            emitEvent(events, EventType::SkillTrigger, *from, to, kNoCard, 1, "早八",
                      "早八猪怨气爆发，伤害 +1！");
        }
    }

    if (state_.isValidPlayer(to)) {
        const PlayerState& tp = state_.player(to);
        if (isCuipi(tp.character)) {
            dmg += 1;
            emitEvent(events, EventType::SkillTrigger, to, from, kNoCard, 1, "脆皮",
                      "脆皮猪一碰就碎，受到伤害 +1！");
        }
    }
}

void GameEngine::onAfterDamageSkills(OptionalPlayerId from, PlayerId to, int dmg, bool eePeachHeal,
                                     std::vector<GameEvent>& events) {
    (void)to;
    (void)dmg;
    if (from.has_value() && state_.isAlive(*from)) {
        PlayerState& fp = state_.player(*from);
        if (eePeachHeal && isEe(fp.character) && fp.hp < fp.maxHp) {
            fp.hp = (std::min)(fp.hp + 1, fp.maxHp);
            emitEvent(events, EventType::Heal, *from, *from, kNoCard, 1, "干饭",
                      "饿饿猪「干饭」命中，回复 1 点体力");
        }
    }
}

void GameEngine::onPlayerDyingSkill(OptionalPlayerId killer, PlayerId dead,
                                    std::vector<GameEvent>& events) {
    const PlayerState& dp = state_.player(dead);
    if (!isCuipi(dp.character) || !killer.has_value() || *killer == dead || !state_.isAlive(*killer)) {
        return;
    }

    const PlayerId kid = *killer;
    bool dropHand = true;
    if (IAIPolicy* pol = policyFor(kid)) {
        dropHand = pol->chooseCuipiPenaltyDropHand(buildObservation(kid), rng_.aiPlayerRng[kid]);
    } else {
        dropHand = (state_.player(kid).hp > 1);
    }

    PlayerState& kp = state_.player(kid);
    if (dropHand) {
        while (!state_.zones.hand(kid).empty()) {
            const CardId c = state_.zones.hand(kid).front();
            (void)state_.zones.moveCard(c, CardLocation::hand(kid), CardLocation::discardPile());
        }
        emitEvent(events, EventType::SkillTrigger, dead, kid, kNoCard, 1, "爆金币",
                  "脆皮猪「爆金币」！杀手弃置全部手牌并失去 1 点体力");
        loseHp(kid, 1, dead, events);
    } else {
        for (uint8_t s = 0; s < kEquipSlotCount; ++s) {
            const CardId eq = state_.zones.equipSlot(kid, s);
            if (eq != kNoCard) {
                (void)state_.zones.moveCard(eq, CardLocation::equip(kid, s), CardLocation::discardPile());
            }
        }
        kp.flipped = true;
        emitEvent(events, EventType::SkillTrigger, dead, kid, kNoCard, 0, "爆金币",
                  "脆皮猪「爆金币」！杀手弃置全部装备并翻面");
    }
}

void GameEngine::onTurnEndSkills(PlayerId pid, std::vector<GameEvent>& events) {
    PlayerState& p = state_.player(pid);

    // 期末猪「抱佛脚」回合末弃所有♣牌
    if (isQimo(p.character) && p.baofojiaoUsed) {
        std::vector<CardId> clubs;
        for (CardId c : state_.zones.hand(pid)) {
            if (cardSuit(c) == SUIT_CLUB) clubs.push_back(c);
        }
        for (CardId c : clubs) {
            (void)state_.zones.moveCard(c, CardLocation::hand(pid), CardLocation::discardPile());
        }
        if (!clubs.empty()) {
            emitEvent(events, EventType::SkillTrigger, pid, pid, kNoCard, static_cast<int>(clubs.size()), "抱佛脚",
                      "期末猪弃置全部♣牌（" + std::to_string(clubs.size()) + "张）");
        }
    }

    // 羽球猪「下网」：未造成伤害弃全部♦牌
    if (isYuqiu(p.character) && p.damageDealt == 0) {
        std::vector<CardId> diamonds;
        for (CardId c : state_.zones.hand(pid)) {
            if (cardSuit(c) == SUIT_DIAMOND) diamonds.push_back(c);
        }
        for (CardId c : diamonds) {
            (void)state_.zones.moveCard(c, CardLocation::hand(pid), CardLocation::discardPile());
        }
        if (!diamonds.empty()) {
            emitEvent(events, EventType::SkillTrigger, pid, pid, kNoCard, static_cast<int>(diamonds.size()), "下网",
                      "羽球猪发动「下网」，弃置全部♦牌（" + std::to_string(diamonds.size()) + "张）");
        }
    }

    // 打工猪「猝死」：手牌数 > 体力上限，统一走 loseHp(pid, 1)（修复 B-08，绝不双重扣血）
    if (isDagong(p.character) && static_cast<int>(state_.zones.hand(pid).size()) > p.maxHp) {
        emitEvent(events, EventType::SkillTrigger, pid, pid, kNoCard, 1, "猝死",
                  "打工猪加班过度触发「猝死」，失去 1 点体力");
        loseHp(pid, 1, std::nullopt, events);
    }
}

ActionOutcome GameEngine::executeUseSkill(const GameCommand& cmd, std::vector<GameEvent>& events) {
    const PlayerId actor = cmd.actor;
    PlayerState& ap = state_.player(actor);

    switch (cmd.skill) {
        case SkillChoice::DaoyuanLeave: {
            const PlayerId tid = *cmd.target;
            if (!state_.zones.moveCard(cmd.cardId, CardLocation::hand(actor), CardLocation::discardPile())) {
                return ActionOutcome::Rejected;
            }
            ap.qingjiaUsed = true;
            PlayerState& tp = state_.player(tid);
            tp.hp = (std::min)(tp.hp + 1, tp.maxHp);
            tp.cannotKill = true;
            emitEvent(events, EventType::Heal, actor, tid, cmd.cardId, 1, "请假条",
                      "导员猪批了「请假条」，" + std::string(charName(tp.character)) + " 回复 1 血且本回合禁杀");
            return ActionOutcome::Applied;
        }
        case SkillChoice::JiaxinDraw:
        case SkillChoice::JiaxinDiscard: {
            const PlayerId tid = *cmd.target;
            ap.jiaxinUsed = true;
            const bool isTargetJiahao = isJiahao(state_.player(tid).character);
            if (cmd.skill == SkillChoice::JiaxinDraw || isTargetJiahao) {
                (void)drawCardToHand(tid, events);
            }
            if ((cmd.skill == SkillChoice::JiaxinDiscard || isTargetJiahao) && !state_.zones.hand(tid).empty()) {
                const auto& th = state_.zones.hand(tid);
                const size_t ri = static_cast<size_t>(randBounded(state_.gameRng, th.size()));
                const CardId dc = th[ri];
                (void)state_.zones.moveCard(dc, CardLocation::hand(tid), CardLocation::discardPile());
            }
            emitEvent(events, EventType::SkillTrigger, actor, tid, kNoCard, 1, "叫错了",
                      std::string("嘉欣猪对 ") + charName(state_.player(tid).character) + " 发动「叫错了」" +
                      (isTargetJiahao ? "（命中嘉豪双效！）" : ""));
            return ActionOutcome::Applied;
        }
        case SkillChoice::ZaobaAlarm: {
            ap.alarmUsed = true;
            const int want = ap.maxHp - ap.hp;
            const int recastN = (std::min)(want, static_cast<int>(state_.zones.hand(actor).size()));
            for (int k = 0; k < recastN; ++k) {
                const CardId dc = state_.zones.hand(actor).front();
                (void)state_.zones.moveCard(dc, CardLocation::hand(actor), CardLocation::discardPile());
            }
            for (int k = 0; k < recastN; ++k) {
                (void)drawCardToHand(actor, events);
            }
            emitEvent(events, EventType::SkillTrigger, actor, actor, kNoCard, recastN, "闹钟",
                      "早八猪发动「闹钟」，重铸 " + std::to_string(recastN) + " 张牌");
            return ActionOutcome::Applied;
        }
        default:
            return ActionOutcome::Rejected;
    }
}

} // namespace pig
