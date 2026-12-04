#include "core/game_engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/logger.h"
#include "core/state_hash.h"
#include "core/versions.h"

namespace pig {

namespace {

bool hasWeaponNamed(const GameState& st, PlayerId pid, const char* name) {
    const CardId wp = st.zones.equipSlot(pid, kEquipSlotWeapon);
    return wp != kNoCard && std::strcmp(cardName(wp), name) == 0;
}

bool hasArmorNamed(const GameState& st, PlayerId pid, const char* name) {
    const CardId ar = st.zones.equipSlot(pid, kEquipSlotArmor);
    return ar != kNoCard && std::strcmp(cardName(ar), name) == 0;
}

bool playerHasAnyCard(const GameState& st, PlayerId pid) {
    if (!st.zones.hand(pid).empty()) return true;
    for (uint8_t s = 0; s < kEquipSlotCount; ++s) {
        if (st.zones.equipSlot(pid, s) != kNoCard) return true;
    }
    for (uint8_t s = 0; s < kDelayedSlotCount; ++s) {
        if (st.zones.delayedSlot(pid, s) != kNoCard) return true;
    }
    return false;
}

} // namespace

GameEngine::GameEngine() = default;

void GameEngine::setDefaultPolicy(std::unique_ptr<IAIPolicy> policy) {
    defaultPolicy_ = std::move(policy);
}

void GameEngine::setPlayerPolicy(PlayerId pid, std::unique_ptr<IAIPolicy> policy) {
    if (pid >= 1 && pid <= kMaxPlayers) {
        playerPolicies_[pid] = std::move(policy);
    }
}

void GameEngine::clearPlayerPolicies() {
    for (auto& p : playerPolicies_) p.reset();
}

IAIPolicy* GameEngine::policyFor(PlayerId pid) const {
    if (pid >= 1 && pid <= kMaxPlayers && playerPolicies_[pid]) {
        return playerPolicies_[pid].get();
    }
    return defaultPolicy_.get();
}

void GameEngine::notifyPublicEvent(const GameEvent& ev) {
    if (defaultPolicy_) defaultPolicy_->onPublicEvent(ev);
    for (size_t i = 1; i <= kMaxPlayers; ++i) {
        if (playerPolicies_[i]) playerPolicies_[i]->onPublicEvent(ev);
    }
}

void GameEngine::emitEvent(std::vector<GameEvent>& out, EventType type, OptionalPlayerId actor,
                           OptionalPlayerId target, CardId cardId, int amount,
                           const std::string& skillTag, const std::string& text,
                           bool isFriendlySplash) {
    GameEvent ev{};
    ev.seq = state_.nextEventSeq++;
    ev.round = state_.round;
    ev.type = type;
    ev.actor = actor;
    ev.target = target;
    ev.cardId = cardId;
    ev.amount = amount;
    ev.skillTag = skillTag;
    ev.text = text;
    ev.isFriendlySplash = isFriendlySplash;
    out.push_back(ev);

    if (!state_.config.silentLog && !text.empty()) {
        state_.recentLog.push_back(text);
        if (state_.recentLog.size() > 600) {
            state_.recentLog.erase(state_.recentLog.begin(), state_.recentLog.begin() + 200);
        }
    }
    notifyPublicEvent(ev);
}

// ==================== 共享纯规则静态查询 ====================
bool GameEngine::isAlly(const GameState& st, PlayerId a, PlayerId b) {
    if (!st.isValidPlayer(a) || !st.isValidPlayer(b)) return false;
    if (a == b) return true;
    const PlayerState& pa = st.player(a);
    const PlayerState& pb = st.player(b);
    if (st.config.mode == MatchMode::TeamBattle) {
        return pa.team != TeamId::None && pa.team == pb.team;
    }
    if (pa.identity == ID_MP || pa.identity == ID_ZP) {
        return pb.identity == ID_MP || pb.identity == ID_ZP;
    }
    if (pa.identity == ID_FP) {
        return pb.identity == ID_FP;
    }
    return false; // ID_NJ 独立阵营无盟友
}

int GameEngine::computeDistance(const GameState& st, PlayerId a, PlayerId b) {
    if (!st.isValidPlayer(a) || !st.isValidPlayer(b)) return 99;
    if (a == b) return 0;

    const PlayerState& pa = st.player(a);
    const PlayerState& pb = st.player(b);
    int dist = 1;

    if (st.config.mode == MatchMode::TeamBattle) {
        if (pa.team == pb.team) {
            dist = 1;
        } else {
            const int sa = (pa.teamSlot >= 1 && pa.teamSlot <= 5) ? pa.teamSlot : 1;
            const int sb = (pb.teamSlot >= 1 && pb.teamSlot <= 5) ? pb.teamSlot : 1;
            const int diff = std::abs(sa - sb);
            const int wrap = 5 - diff;
            dist = (diff < wrap ? diff : wrap) + 1;
        }
    } else {
        const int d1 = std::abs(static_cast<int>(a) - static_cast<int>(b));
        const int d2 = st.playerCount - d1;
        dist = (d1 < d2) ? d1 : d2;
    }

    // 统一在经典和团战模式下叠加 +1/-1 坐骑修正（修复 B-09）
    if (st.zones.equipSlot(b, kEquipSlotMountP1) != kNoCard) dist += 1;
    if (st.zones.equipSlot(a, kEquipSlotMountM1) != kNoCard) dist -= 1;
    if (dist < 1) dist = 1;

    // 导员猪「收到」：出牌阶段/距离检查无视距离限制
    if (isDaoyuan(pa.character)) {
        dist = 1;
    }
    return dist;
}

int GameEngine::attackRange(const GameState& st, PlayerId pid) {
    if (!st.isValidPlayer(pid)) return 1;
    const CardId wp = st.zones.equipSlot(pid, kEquipSlotWeapon);
    if (wp == kNoCard) return 1;
    const int r = cardDef(wp).range;
    return (r > 0) ? r : 1;
}

bool GameEngine::canTargetWithKill(const GameState& st, PlayerId from, PlayerId to, CardId cardId) {
    if (!st.isAlive(from) || !st.isAlive(to) || from == to) return false;
    const PlayerState& pf = st.player(from);
    const PlayerState& pt = st.player(to);
    if (pf.flipped) return false;
    if (pf.cannotKill) return false;
    if (st.config.mode == MatchMode::TeamBattle && isAlly(st, from, to)) return false;
    if (isKunkun(pt.character) && pt.flipped) return false;
    if (computeDistance(st, from, to) > attackRange(st, from)) return false;
    (void)cardId;
    return true;
}

RejectReason GameEngine::validateCommand(const GameState& st, const GameCommand& cmd) {
    if (st.isGameOver()) return RejectReason::GameAlreadyOver;
    if (cmd.type == CommandType::StepPhase) return RejectReason::None;

    if (!st.isValidPlayer(cmd.actor)) return RejectReason::InvalidActor;
    const PlayerState& actor = st.player(cmd.actor);
    if (!actor.alive) return RejectReason::ActorNotAlive;

    if (cmd.type == CommandType::EndPlayPhase) {
        if (st.phase != TurnPhase::Play || st.currentPlayer != cmd.actor) {
            return RejectReason::WrongPhaseOrTurn;
        }
        return RejectReason::None;
    }

    if (cmd.type == CommandType::UseSkill) {
        if (st.phase != TurnPhase::Play || st.currentPlayer != cmd.actor) {
            return RejectReason::WrongPhaseOrTurn;
        }
        switch (cmd.skill) {
            case SkillChoice::DaoyuanLeave: {
                if (!isDaoyuan(actor.character)) return RejectReason::SkillConditionNotMet;
                if (actor.qingjiaUsed) return RejectReason::SkillAlreadyUsed;
                if (!isValidCardId(cmd.cardId) ||
                    st.zones.locationOf(cmd.cardId) != CardLocation::hand(cmd.actor) ||
                    cardSuit(cmd.cardId) != SUIT_CLUB) {
                    return RejectReason::SkillConditionNotMet;
                }
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target)) return RejectReason::InvalidTarget;
                if (st.config.mode == MatchMode::TeamBattle && !isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::InvalidTarget;
                }
                const PlayerState& tgt = st.player(*cmd.target);
                if (tgt.hp >= tgt.maxHp) return RejectReason::FullHpNoHeal;
                return RejectReason::None;
            }
            case SkillChoice::JiaxinDraw:
            case SkillChoice::JiaxinDiscard: {
                if (!isJiaxin(actor.character)) return RejectReason::SkillConditionNotMet;
                if (actor.jiaxinUsed) return RejectReason::SkillAlreadyUsed;
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (cmd.skill == SkillChoice::JiaxinDiscard) {
                    if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                        return RejectReason::FriendlyFireForbidden;
                    }
                    if (st.zones.hand(*cmd.target).empty()) return RejectReason::SkillConditionNotMet;
                } else {
                    if (st.config.mode == MatchMode::TeamBattle && !isAlly(st, cmd.actor, *cmd.target)) {
                        return RejectReason::InvalidTarget;
                    }
                }
                return RejectReason::None;
            }
            case SkillChoice::ZaobaAlarm: {
                if (!isZaoba(actor.character)) return RejectReason::SkillConditionNotMet;
                if (actor.alarmUsed) return RejectReason::SkillAlreadyUsed;
                const int lost = actor.maxHp - actor.hp;
                if (lost <= 0 || st.zones.hand(cmd.actor).empty()) return RejectReason::SkillConditionNotMet;
                return RejectReason::None;
            }
            case SkillChoice::QingzhongDraw:
            case SkillChoice::QingzhongDrop:
                // 轻重猪「红♠ / 黑♥」在自然牌组中不成立（拎不清角色梗）
                return RejectReason::SkillConditionNotMet;
            default:
                return RejectReason::SkillConditionNotMet;
        }
    }

    if (cmd.type == CommandType::PlayCard) {
        if (st.phase != TurnPhase::Play || st.currentPlayer != cmd.actor) {
            return RejectReason::WrongPhaseOrTurn;
        }
        if (!isValidCardId(cmd.cardId) ||
            st.zones.locationOf(cmd.cardId) != CardLocation::hand(cmd.actor)) {
            return RejectReason::CardNotInHand;
        }

        const char nativeType = cardType(cmd.cardId);
        const char effType = (cmd.asType != 0) ? cmd.asType : nativeType;
        if (effType != nativeType) {
            bool undodgeable = false;
            if (!canUseAsType(actor.character, cmd.cardId, effType, undodgeable)) {
                return RejectReason::InvalidCardType;
            }
        }

        switch (effType) {
            case 'P':
                if (actor.hp >= actor.maxHp) return RejectReason::FullHpNoHeal;
                if (cmd.target.has_value() && *cmd.target != cmd.actor) return RejectReason::InvalidTarget;
                return RejectReason::None;

            case 'E':
                if (cardEquipKind(cmd.cardId) == EquipKind::None) return RejectReason::NoValidEquipmentSlot;
                return RejectReason::None;

            case 'Z':
                if (actor.wineBuff) return RejectReason::SkillAlreadyUsed;
                return RejectReason::None;

            case 'K': {
                if (actor.flipped) return RejectReason::TargetImmuneFlipped;
                if (actor.cannotKill) return RejectReason::CannotKillDebuff;
                const bool unlimited = hasWeaponNamed(st, cmd.actor, "诸葛连弩");
                if (!unlimited && actor.killUsed >= 1) return RejectReason::KillLimitReached;
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::FriendlyFireForbidden;
                }
                const PlayerState& tgt = st.player(*cmd.target);
                if (isKunkun(tgt.character) && tgt.flipped) return RejectReason::TargetImmuneFlipped;
                if (computeDistance(st, cmd.actor, *cmd.target) > attackRange(st, cmd.actor)) {
                    return RejectReason::OutOfRange;
                }
                return RejectReason::None;
            }

            case 'F':
            case 'L': {
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::FriendlyFireForbidden;
                }
                return RejectReason::None;
            }

            case 'G': {
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::FriendlyFireForbidden;
                }
                if (!playerHasAnyCard(st, *cmd.target)) return RejectReason::InvalidTarget;
                return RejectReason::None;
            }

            case 'S': {
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::FriendlyFireForbidden;
                }
                if (computeDistance(st, cmd.actor, *cmd.target) > 1) return RejectReason::OutOfRange;
                if (!playerHasAnyCard(st, *cmd.target)) return RejectReason::InvalidTarget;
                return RejectReason::None;
            }

            case 'U': {
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::FriendlyFireForbidden;
                }
                if (computeDistance(st, cmd.actor, *cmd.target) > 1) return RejectReason::OutOfRange;
                return RejectReason::None;
            }

            case 'R': {
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::FriendlyFireForbidden;
                }
                if (st.zones.hand(*cmd.target).empty()) return RejectReason::InvalidTarget;
                return RejectReason::None;
            }

            case 'V': {
                if (!cmd.target.has_value() || !cmd.secondaryTarget.has_value()) {
                    return RejectReason::InvalidTarget;
                }
                const PlayerId t1 = *cmd.target;
                const PlayerId t2 = *cmd.secondaryTarget;
                if (!st.isAlive(t1) || !st.isAlive(t2) || t1 == cmd.actor || t2 == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (t1 == t2) return RejectReason::DuplicateChainTarget;
                if (st.config.mode == MatchMode::TeamBattle &&
                    (isAlly(st, cmd.actor, t1) || isAlly(st, cmd.actor, t2))) {
                    return RejectReason::FriendlyFireForbidden;
                }
                return RejectReason::None;
            }

            case 'B': {
                if (!cmd.target.has_value() || !st.isAlive(*cmd.target) || *cmd.target == cmd.actor) {
                    return RejectReason::InvalidTarget;
                }
                if (st.config.mode == MatchMode::TeamBattle && isAlly(st, cmd.actor, *cmd.target)) {
                    return RejectReason::FriendlyFireForbidden;
                }
                if (st.zones.equipSlot(*cmd.target, kEquipSlotWeapon) == kNoCard) {
                    return RejectReason::NoEligibleVictim;
                }
                if (cmd.secondaryTarget.has_value()) {
                    const PlayerId v = *cmd.secondaryTarget;
                    if (!st.isAlive(v) || v == *cmd.target) return RejectReason::NoEligibleVictim;
                }
                return RejectReason::None;
            }

            case 'N':
            case 'W':
            case 'C':
            case 'H':
            case 'Y':
            case 'T':
                return RejectReason::None;

            default:
                return RejectReason::InvalidCardType;
        }
    }

    return RejectReason::InvalidCardType;
}

std::vector<GameCommand> GameEngine::listLegalPlayCommands(const GameState& st, PlayerId pid) {
    std::vector<GameCommand> cmds;
    if (st.isGameOver() || st.phase != TurnPhase::Play || st.currentPlayer != pid || !st.isAlive(pid)) {
        return cmds;
    }

    auto tryAdd = [&](const GameCommand& cmd) {
        if (validateCommand(st, cmd) == RejectReason::None) {
            cmds.push_back(cmd);
        }
    };

    const PlayerState& self = st.player(pid);
    const auto& hand = st.zones.hand(pid);

    // 1. 枚举手牌的原生出牌与角色转换出牌
    for (CardId cid : hand) {
        const char ct = cardType(cid);

        auto enumerateForType = [&](char effType, char asTypeField) {
            if (effType == 'P' || effType == 'E' || effType == 'Z' ||
                effType == 'N' || effType == 'W' || effType == 'C' ||
                effType == 'H' || effType == 'Y' || effType == 'T') {
                GameCommand cmd{};
                cmd.type = CommandType::PlayCard;
                cmd.actor = pid;
                cmd.cardId = cid;
                cmd.asType = asTypeField;
                if (effType == 'P' || effType == 'E' || effType == 'Z' || effType == 'T') {
                    cmd.target = pid;
                }
                tryAdd(cmd);
            } else if (effType == 'K' || effType == 'F' || effType == 'G' ||
                       effType == 'S' || effType == 'L' || effType == 'U' || effType == 'R') {
                for (int t = 1; t <= st.playerCount; ++t) {
                    const PlayerId tid = static_cast<PlayerId>(t);
                    if (tid == pid || !st.isAlive(tid)) continue;
                    GameCommand cmd{};
                    cmd.type = CommandType::PlayCard;
                    cmd.actor = pid;
                    cmd.cardId = cid;
                    cmd.target = tid;
                    cmd.asType = asTypeField;
                    tryAdd(cmd);
                }
            } else if (effType == 'B') {
                for (int t = 1; t <= st.playerCount; ++t) {
                    const PlayerId tid = static_cast<PlayerId>(t);
                    if (tid == pid || !st.isAlive(tid)) continue;
                    if (st.zones.equipSlot(tid, kEquipSlotWeapon) == kNoCard) continue;
                    // 优先找 1 个射程内合法受害者
                    OptionalPlayerId victim = std::nullopt;
                    for (int v = 1; v <= st.playerCount; ++v) {
                        const PlayerId vid = static_cast<PlayerId>(v);
                        if (vid != tid && vid != pid && st.isAlive(vid)) {
                            victim = vid;
                            break;
                        }
                    }
                    GameCommand cmd{};
                    cmd.type = CommandType::PlayCard;
                    cmd.actor = pid;
                    cmd.cardId = cid;
                    cmd.target = tid;
                    cmd.secondaryTarget = victim;
                    cmd.asType = asTypeField;
                    tryAdd(cmd);
                }
            } else if (effType == 'V') {
                std::vector<PlayerId> candidates;
                for (int t = 1; t <= st.playerCount; ++t) {
                    const PlayerId tid = static_cast<PlayerId>(t);
                    if (tid == pid || !st.isAlive(tid)) continue;
                    if (st.config.mode == MatchMode::TeamBattle && isAlly(st, pid, tid)) continue;
                    candidates.push_back(tid);
                }
                for (size_t a = 0; a < candidates.size(); ++a) {
                    for (size_t b = a + 1; b < candidates.size(); ++b) {
                        GameCommand cmd{};
                        cmd.type = CommandType::PlayCard;
                        cmd.actor = pid;
                        cmd.cardId = cid;
                        cmd.target = candidates[a];
                        cmd.secondaryTarget = candidates[b];
                        cmd.asType = asTypeField;
                        tryAdd(cmd);
                    }
                }
            }
        };

        enumerateForType(ct, 0);

        // 角色卡牌转换技：舔芋♠→桃、羽球♦→不可闪杀、饿饿桃→杀
        bool undodgeable = false;
        if (ct != 'P' && canUseAsType(self.character, cid, 'P', undodgeable)) {
            enumerateForType('P', 'P');
        }
        if (ct != 'K' && canUseAsType(self.character, cid, 'K', undodgeable)) {
            enumerateForType('K', 'K');
        }
    }

    // 2. 枚举角色主动技能
    if (isDaoyuan(self.character) && !self.qingjiaUsed) {
        for (CardId cid : hand) {
            if (cardSuit(cid) != SUIT_CLUB) continue;
            for (int t = 1; t <= st.playerCount; ++t) {
                const PlayerId tid = static_cast<PlayerId>(t);
                GameCommand cmd{};
                cmd.type = CommandType::UseSkill;
                cmd.actor = pid;
                cmd.cardId = cid;
                cmd.target = tid;
                cmd.skill = SkillChoice::DaoyuanLeave;
                tryAdd(cmd);
            }
            break; // 同花色选一张即可减少重复候选
        }
    }
    if (isJiaxin(self.character) && !self.jiaxinUsed) {
        for (int t = 1; t <= st.playerCount; ++t) {
            const PlayerId tid = static_cast<PlayerId>(t);
            if (tid == pid || !st.isAlive(tid)) continue;
            GameCommand cDraw{};
            cDraw.type = CommandType::UseSkill;
            cDraw.actor = pid;
            cDraw.target = tid;
            cDraw.skill = SkillChoice::JiaxinDraw;
            tryAdd(cDraw);

            GameCommand cDrop{};
            cDrop.type = CommandType::UseSkill;
            cDrop.actor = pid;
            cDrop.target = tid;
            cDrop.skill = SkillChoice::JiaxinDiscard;
            tryAdd(cDrop);
        }
    }
    if (isZaoba(self.character) && !self.alarmUsed) {
        GameCommand cmd{};
        cmd.type = CommandType::UseSkill;
        cmd.actor = pid;
        cmd.skill = SkillChoice::ZaobaAlarm;
        tryAdd(cmd);
    }

    // 3. 永远包含显式结束出牌阶段命令，保障回退 100% 合法
    GameCommand endCmd{};
    endCmd.type = CommandType::EndPlayPhase;
    endCmd.actor = pid;
    cmds.push_back(endCmd);
    return cmds;
}

std::vector<GameCommand> GameEngine::listLegalResponses(const GameState& st, PlayerId responder,
                                                        const ResponseContext& ctx) {
    std::vector<GameCommand> res;
    if (!st.isAlive(responder)) return res;

    const PlayerState& rp = st.player(responder);
    const auto& hand = st.zones.hand(responder);

    for (CardId cid : hand) {
        const char ct = cardType(cid);
        bool undodgeable = false;
        switch (ctx.kind) {
            case ResponseKind::Wuxie:
                if (ct == 'J') {
                    GameCommand c{};
                    c.type = CommandType::RespondWuxie;
                    c.actor = responder;
                    c.cardId = cid;
                    c.target = ctx.subject;
                    res.push_back(c);
                }
                break;
            case ResponseKind::Dodge:
            case ResponseKind::AoeDodge:
                if (!ctx.undodgeable && ct == 'D') {
                    GameCommand c{};
                    c.type = CommandType::RespondDodge;
                    c.actor = responder;
                    c.cardId = cid;
                    res.push_back(c);
                }
                break;
            case ResponseKind::DuelKill:
            case ResponseKind::AoeKill:
                if (ct == 'K' || canUseAsType(rp.character, cid, 'K', undodgeable)) {
                    GameCommand c{};
                    c.type = CommandType::RespondKill;
                    c.actor = responder;
                    c.cardId = cid;
                    c.asType = (ct == 'K') ? 0 : 'K';
                    res.push_back(c);
                }
                break;
            case ResponseKind::DyingPeach:
                if (ct == 'P' || (responder == ctx.subject && canUseAsType(rp.character, cid, 'P', undodgeable))) {
                    GameCommand c{};
                    c.type = CommandType::RespondPeach;
                    c.actor = responder;
                    c.cardId = cid;
                    c.target = ctx.subject;
                    c.asType = (ct == 'P') ? 0 : 'P';
                    res.push_back(c);
                }
                break;
            case ResponseKind::KunkunWake:
                if (cardIsBasic(cid)) {
                    GameCommand c{};
                    c.type = CommandType::RespondDodge; // 复用响应弃基本牌
                    c.actor = responder;
                    c.cardId = cid;
                    res.push_back(c);
                }
                break;
        }
    }

    // 响应阶段始终包含显式合法 Decline / Pass
    GameCommand decline{};
    decline.type = CommandType::Decline;
    decline.actor = responder;
    res.push_back(decline);
    return res;
}

// ==================== 共享终局判定（P0-3 & P0-5） ====================
TerminalVerdict GameEngine::checkTerminal(const GameState& st) {
    TerminalVerdict v{};
    if (st.termination == MatchTermination::AbortedByStepCap) {
        v.termination = MatchTermination::AbortedByStepCap;
        v.isDraw = false;
        v.winnerTeam = TeamId::None;
        v.winnerLabel = "步数熔断作废";
        return v;
    }

    if (st.config.mode == MatchMode::TeamBattle) {
        int redAlive = 0, blueAlive = 0;
        int redHp = 0, blueHp = 0;
        for (const auto& p : st.players) {
            if (!p.alive) continue;
            const int effHp = (p.hp > 0) ? p.hp : 0;
            if (p.team == TeamId::Red) { redAlive++; redHp += effHp; }
            else if (p.team == TeamId::Blue) { blueAlive++; blueHp += effHp; }
        }

        // Priority 1: 双方同时全灭
        if (redAlive == 0 && blueAlive == 0) {
            v.termination = MatchTermination::Normal;
            v.isDraw = true;
            v.winnerTeam = TeamId::None;
            v.winnerLabel = "平局";
            return v;
        }
        // Priority 2: 单方全灭
        if (redAlive == 0) {
            v.termination = MatchTermination::Normal;
            v.isDraw = false;
            v.winnerTeam = TeamId::Blue;
            v.winnerLabel = "蓝队";
            return v;
        }
        if (blueAlive == 0) {
            v.termination = MatchTermination::Normal;
            v.isDraw = false;
            v.winnerTeam = TeamId::Red;
            v.winnerLabel = "红队";
            return v;
        }
        // Priority 3: 超过 maxRounds (默认 20 轮) 按 (aliveCount, totalAliveHp) 字典序裁定
        if (st.round > st.config.maxRounds) {
            v.termination = MatchTermination::RoundLimit;
            if (redAlive > blueAlive || (redAlive == blueAlive && redHp > blueHp)) {
                v.isDraw = false;
                v.winnerTeam = TeamId::Red;
                v.winnerLabel = "红队";
            } else if (blueAlive > redAlive || (blueAlive == redAlive && blueHp > redHp)) {
                v.isDraw = false;
                v.winnerTeam = TeamId::Blue;
                v.winnerLabel = "蓝队";
            } else {
                v.isDraw = true;
                v.winnerTeam = TeamId::None;
                v.winnerLabel = "平局";
            }
            return v;
        }
        return v;
    }

    // Classic 经典身份模式
    bool mpAlive = false;
    int loyalAlive = 0, rebelAlive = 0, spyAlive = 0;
    int loyalHp = 0, rebelHp = 0, spyHp = 0;
    for (const auto& p : st.players) {
        if (!p.alive) continue;
        const int effHp = (p.hp > 0) ? p.hp : 0;
        if (p.identity == ID_MP) { mpAlive = true; loyalAlive++; loyalHp += effHp; }
        else if (p.identity == ID_ZP) { loyalAlive++; loyalHp += effHp; }
        else if (p.identity == ID_FP) { rebelAlive++; rebelHp += effHp; }
        else if (p.identity == ID_NJ) { spyAlive++; spyHp += effHp; }
    }
    const int totalAlive = loyalAlive + rebelAlive + spyAlive;

    // Priority 1: 全员阵亡
    if (totalAlive == 0) {
        v.termination = MatchTermination::Normal;
        v.isDraw = true;
        v.winnerLabel = "平局";
        return v;
    }
    // Priority 2: 主猪阵亡
    if (!mpAlive) {
        v.termination = MatchTermination::Normal;
        v.isDraw = false;
        if (totalAlive == 1 && spyAlive == 1) {
            v.winnerLabel = "内奸";
        } else {
            v.winnerLabel = "反猪";
        }
        return v;
    }
    // Priority 3: 反猪与内奸全灭
    if (rebelAlive == 0 && spyAlive == 0) {
        v.termination = MatchTermination::Normal;
        v.isDraw = false;
        v.winnerLabel = "主猪";
        return v;
    }
    // Priority 4: 超过 60 轮按 (aliveCount, totalAliveHp) 严格字典序比较（第三轮 P0-5）
    if (st.round > st.config.maxRounds) {
        v.termination = MatchTermination::RoundLimit;
        struct GroupScore { int alive; int hp; const char* label; };
        const std::array<GroupScore, 3> groups = {{
            { loyalAlive, loyalHp, "主猪" },
            { rebelAlive, rebelHp, "反猪" },
            { spyAlive,   spyHp,   "内奸" }
        }};
        int bestIdx = 0;
        bool tied = false;
        for (int i = 1; i < 3; ++i) {
            const auto& cur = groups[i];
            const auto& best = groups[bestIdx];
            if (cur.alive > best.alive || (cur.alive == best.alive && cur.hp > best.hp)) {
                bestIdx = i;
                tied = false;
            } else if (cur.alive == best.alive && cur.hp == best.hp) {
                tied = true;
            }
        }
        if (tied) {
            v.isDraw = true;
            v.winnerLabel = "平局";
        } else {
            v.isDraw = false;
            v.winnerLabel = groups[bestIdx].label;
        }
        return v;
    }

    return v;
}

bool GameEngine::validateTeamSlots(const GameState& st, std::string* error) {
    if (st.config.mode != MatchMode::TeamBattle) return true;
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    std::array<bool, kMaxPlayers + 1> seen{};
    auto checkSlots = [&](const std::array<PlayerId, 5>& slots, TeamId team, PlayerId minId, PlayerId maxId) -> bool {
        bool sawEmpty = false;
        for (int i = 0; i < 5; ++i) {
            const PlayerId pid = slots[i];
            if (pid == kNoPlayer) {
                sawEmpty = true;
                continue;
            }
            if (sawEmpty) return fail("non-compact slot gap detected");
            if (pid < minId || pid > maxId || !st.isValidPlayer(pid)) return fail("slot pid out of team range");
            if (seen[pid]) return fail("duplicate pid in team slots");
            seen[pid] = true;
            const PlayerState& p = st.player(pid);
            if (p.team != team) return fail("slot pid belongs to wrong team");
            if (p.teamSlot != i + 1) return fail("player teamSlot mismatch");
            if (!p.alive) return fail("dead player still occupies team slot");
        }
        return true;
    };

    if (!checkSlots(st.redSlots, TeamId::Red, 1, 5)) return false;
    if (!checkSlots(st.blueSlots, TeamId::Blue, 6, 10)) return false;

    for (int pid = 1; pid <= st.playerCount; ++pid) {
        const PlayerState& p = st.player(static_cast<PlayerId>(pid));
        if (p.alive && !seen[pid]) return fail("alive player missing from team slots");
        if (!p.alive && p.teamSlot != 0) return fail("dead player still has non-zero teamSlot");
    }
    if (error) error->clear();
    return true;
}

bool GameEngine::validateCardIntegrity(const GameState& st, std::string* error) {
    return st.zones.validateIntegrity(error);
}

// ==================== 初始化对局 ====================
void GameEngine::initMatch(const MatchConfig& cfg) {
    state_ = GameState{};
    state_.config = cfg;
    rng_.reseed(cfg.masterSeed);
    state_.gameRng = rng_.gameRng;

    if (cfg.mode == MatchMode::TeamBattle) {
        state_.playerCount = 10;
        if (state_.config.maxRounds <= 0) state_.config.maxRounds = 20;
        if (state_.config.maxSteps <= 0)  state_.config.maxSteps = 50000;
    } else {
        int n = cfg.playerCount;
        if (n < 5) n = 5;
        if (n > 10) n = 10;
        state_.playerCount = n;
        if (state_.config.maxRounds <= 0) state_.config.maxRounds = 60;
        if (state_.config.maxSteps <= 0)  state_.config.maxSteps = 30000;
    }

    state_.players.resize(static_cast<size_t>(state_.playerCount));
    for (int i = 0; i < state_.playerCount; ++i) {
        state_.players[i].id = static_cast<PlayerId>(i + 1);
        state_.players[i].alive = true;
    }

    if (cfg.mode == MatchMode::TeamBattle) {
        std::array<PigCharacter, 10> chars{};
        if (cfg.useFixedCharacters) {
            chars = cfg.fixedCharacters;
            if (!cfg.useFixedTeamOrder) {
                deterministicShuffle(state_.gameRng, chars);
            }
        } else {
            std::array<PigCharacter, CHAR_COUNT> pool{};
            for (int i = 0; i < CHAR_COUNT; ++i) pool[i] = static_cast<PigCharacter>(i);
            deterministicShuffle(state_.gameRng, pool);
            for (int i = 0; i < 10; ++i) chars[i] = pool[i];
        }

        for (int i = 0; i < 5; ++i) {
            auto& pr = state_.players[i];
            pr.team = TeamId::Red;
            pr.identity = ID_ZP;
            pr.teamSlot = i + 1;
            pr.character = chars[i];
            pr.hp = pr.maxHp = charBaseHp(pr.character);
            state_.redSlots[i] = pr.id;

            auto& pb = state_.players[i + 5];
            pb.team = TeamId::Blue;
            pb.identity = ID_FP;
            pb.teamSlot = i + 1;
            pb.character = chars[i + 5];
            pb.hp = pb.maxHp = charBaseHp(pb.character);
            state_.blueSlots[i] = pb.id;
        }
        state_.redFirst = (randBounded(state_.gameRng, 2) == 0);
        buildTeamTurnOrder();
        state_.currentPlayer = state_.turnOrder.empty() ? 1 : state_.turnOrder[0];
    } else {
        if (cfg.useFixedIdentities) {
            for (int i = 0; i < state_.playerCount; ++i) {
                state_.players[i].identity = cfg.fixedIdentities[i];
            }
        } else {
            state_.players[0].identity = ID_MP;
            const int spyCnt = (state_.playerCount % 2 == 1) ? 1 : 0;
            const int rebels = (state_.playerCount - spyCnt) / 2;
            std::vector<int> slots;
            for (int i = 1; i < state_.playerCount; ++i) slots.push_back(i);
            deterministicShuffle(state_.gameRng, slots);
            int idx = 0;
            if (spyCnt > 0) state_.players[slots[idx++]].identity = ID_NJ;
            for (int r = 0; r < rebels && idx < static_cast<int>(slots.size()); ++r) {
                state_.players[slots[idx++]].identity = ID_FP;
            }
            while (idx < static_cast<int>(slots.size())) {
                state_.players[slots[idx++]].identity = ID_ZP;
            }
        }

        for (int i = 0; i < state_.playerCount; ++i) {
            auto& p = state_.players[i];
            p.team = TeamId::None;
            p.character = cfg.useFixedCharacters
                              ? cfg.fixedCharacters[i]
                              : static_cast<PigCharacter>(1 + randRangeInt(state_.gameRng, 0, CHAR_STAT_COUNT - 1));
            int baseHp = charBaseHp(p.character);
            if (p.identity == ID_MP) baseHp += 1;
            p.hp = baseHp;
            p.maxHp = baseHp;
        }
        state_.currentPlayer = 1;
    }

    // 初始化并洗牌 162 张物理牌
    state_.zones.initFullDeck(state_.playerCount);
    state_.zones.shuffleDrawPile(state_.gameRng);

    // 发放初始手牌（早八猪初始少摸 1 张）
    std::vector<GameEvent> initEvents;
    for (int i = 1; i <= state_.playerCount; ++i) {
        const PlayerId pid = static_cast<PlayerId>(i);
        const int drawN = isZaoba(state_.player(pid).character) ? 3 : 4;
        for (int k = 0; k < drawN; ++k) {
            (void)state_.zones.drawTopTo(CardLocation::hand(pid), state_.gameRng);
        }
    }

    state_.round = 1;
    state_.totalSteps = 0;
    state_.phase = TurnPhase::Start;
    state_.termination = MatchTermination::Ongoing;
    onRoundStartSkills(initEvents);

    if (defaultPolicy_) defaultPolicy_->resetMatch(cfg.mode, state_.playerCount);
    for (size_t i = 1; i <= kMaxPlayers; ++i) {
        if (playerPolicies_[i]) playerPolicies_[i]->resetMatch(cfg.mode, state_.playerCount);
    }

    // 初始化 ReplayLog 元数据（P1-3）
    replay_ = ReplayLog{};
    replay_.header.rulesetVersion = RULESET_VERSION;
    replay_.header.replaySchemaVersion = REPLAY_SCHEMA_VERSION;
    replay_.header.rngAlgoVersion = RNG_ALGO_VERSION;
    replay_.header.rngAlgoName = RNG_ALGO_NAME;
    if (auto* pol = policyFor(1)) {
        const auto meta = pol->metadata();
        replay_.header.aiPolicyName = meta.name;
        replay_.header.aiPolicyVersion = meta.version;
        replay_.header.searchBudget = meta.budget;
    }
    replay_.header.matchId = cfg.matchId;
    replay_.header.mode = cfg.mode;
    replay_.header.masterSeed = cfg.masterSeed;
    replay_.header.gameSubSeed = deriveSubSeed(cfg.masterSeed, kRngDomainGame, 0);
    replay_.header.playerCount = state_.playerCount;
    replay_.header.maxRounds = state_.config.maxRounds;
    for (const auto& p : state_.players) {
        replay_.header.initialCharacters.push_back(p.character);
        replay_.header.initialIdentities.push_back(p.identity);
        replay_.header.initialTeams.push_back(p.team);
    }

    if (!cfg.silentLog) {
        state_.recentLog.push_back(cfg.mode == MatchMode::TeamBattle
            ? (state_.redFirst ? "5v5 斗猪猪开战！红队先手" : "5v5 斗猪猪开战！蓝队先手")
            : ("经典猪国杀开局，" + std::to_string(state_.playerCount) + "人局，1号为主猪"));
    }
}

void GameEngine::buildTeamTurnOrder() {
    state_.turnOrder.clear();
    for (int s = 0; s < 5; ++s) {
        const PlayerId r = state_.redSlots[s];
        const PlayerId b = state_.blueSlots[s];
        auto pushAlive = [&](PlayerId pid) {
            if (pid != kNoPlayer && state_.isAlive(pid)) state_.turnOrder.push_back(pid);
        };
        if (state_.redFirst) { pushAlive(r); pushAlive(b); }
        else                 { pushAlive(b); pushAlive(r); }
    }
    state_.turnOrderIdx = 0;
}

PlayerId GameEngine::nextAliveClassic(PlayerId now) const {
    if (state_.playerCount <= 0) return kNoPlayer;
    PlayerId p = static_cast<PlayerId>((now % state_.playerCount) + 1);
    int guard = 0;
    while (p != now && !state_.isAlive(p) && guard < state_.playerCount) {
        p = static_cast<PlayerId>((p % state_.playerCount) + 1);
        guard++;
    }
    return state_.isAlive(p) ? p : kNoPlayer;
}

void GameEngine::applyDeathReplaceIfNeeded(std::vector<GameEvent>& events) {
    if (state_.config.mode != MatchMode::TeamBattle) return;

    auto compactTeam = [&](std::array<PlayerId, 5>& slots, TeamId team) {
        std::array<PlayerId, 5> next{};
        int writeIdx = 0;
        for (int i = 0; i < 5; ++i) {
            const PlayerId pid = slots[i];
            if (pid != kNoPlayer && state_.isAlive(pid)) {
                next[writeIdx] = pid;
                state_.player(pid).teamSlot = writeIdx + 1;
                writeIdx++;
            } else if (pid != kNoPlayer && state_.isValidPlayer(pid)) {
                state_.player(pid).teamSlot = 0;
            }
        }
        if (next != slots) {
            slots = next;
            emitEvent(events, EventType::SystemInfo, std::nullopt, std::nullopt, kNoCard, 0, "",
                      std::string(teamName(team)) + "阵型递补完成");
        }
    };

    compactTeam(state_.redSlots, TeamId::Red);
    compactTeam(state_.blueSlots, TeamId::Blue);
}

void GameEngine::populateMatchResult() {
    state_.result = MatchResult{};
    state_.result.matchId = state_.config.matchId;
    state_.result.mode = state_.config.mode;
    state_.result.masterSeed = state_.config.masterSeed;
    state_.result.termination = state_.termination;
    state_.result.roundsPlayed = state_.round;
    state_.result.totalSteps = state_.totalSteps;

    const TerminalVerdict v = checkTerminal(state_);
    state_.result.isDraw = v.isDraw;
    state_.result.winnerTeam = v.winnerTeam;
    state_.result.winnerLabel = v.winnerLabel;

    state_.result.playerStats.clear();
    for (const auto& p : state_.players) {
        PlayerMatchStats s{};
        s.id = p.id;
        s.character = p.character;
        s.identity = p.identity;
        s.team = p.team;
        s.alive = p.alive;
        s.hp = p.hp;
        s.accumKills = p.accumKills;
        s.accumDamage = p.accumDamage;
        s.accumCards = p.accumCards;
        s.accumRounds = p.accumRounds;
        state_.result.playerStats.push_back(s);
    }
    state_.result.finalStateHash = computeLogicalStateHash(state_);

    replay_.footer.termination = state_.result.termination;
    replay_.footer.isDraw = state_.result.isDraw;
    replay_.footer.winnerTeam = state_.result.winnerTeam;
    replay_.footer.winnerLabel = state_.result.winnerLabel;
    replay_.footer.roundsPlayed = state_.result.roundsPlayed;
    replay_.footer.totalSteps = state_.result.totalSteps;
    replay_.footer.finalStateHash = state_.result.finalStateHash;
}

void GameEngine::finalizeIfTerminal(std::vector<GameEvent>& events) {
    if (state_.isGameOver()) return;
    const TerminalVerdict v = checkTerminal(state_);
    if (v.termination == MatchTermination::Ongoing) return;

    state_.termination = v.termination;
    applyDeathReplaceIfNeeded(events);
    emitEvent(events, EventType::MatchEnd, std::nullopt, std::nullopt, kNoCard, 0, "",
              v.isDraw ? "对局结束：平局" : ("对局结束：" + v.winnerLabel + "胜利！"));
    populateMatchResult();
}

void GameEngine::abortByStepCap(std::vector<GameEvent>& events) {
    if (state_.isGameOver()) return;
    state_.termination = MatchTermination::AbortedByStepCap;
    PIG_LOG_ERROR("engine", "Match " + std::to_string(state_.config.matchId) +
                            " aborted by step cap (" + std::to_string(state_.totalSteps) + ")");
    emitEvent(events, EventType::MatchEnd, std::nullopt, std::nullopt, kNoCard, 0, "熔断",
              "异常触发步数上限，本局作废并将退还押注");
    populateMatchResult();
}

void GameEngine::advanceToNextPlayer(std::vector<GameEvent>& events) {
    applyDeathReplaceIfNeeded(events);
    finalizeIfTerminal(events);
    if (state_.isGameOver()) return;

    if (state_.config.mode == MatchMode::TeamBattle) {
        state_.turnOrderIdx++;
        while (state_.turnOrderIdx < state_.turnOrder.size() &&
               !state_.isAlive(state_.turnOrder[state_.turnOrderIdx])) {
            state_.turnOrderIdx++;
        }
        if (state_.turnOrderIdx >= state_.turnOrder.size()) {
            state_.round++;
            finalizeIfTerminal(events);
            if (state_.isGameOver()) return;
            onRoundStartSkills(events);
            buildTeamTurnOrder();
            if (state_.turnOrder.empty()) {
                finalizeIfTerminal(events);
                return;
            }
        }
        state_.currentPlayer = state_.turnOrder[state_.turnOrderIdx];
    } else {
        const PlayerId prev = state_.currentPlayer;
        const PlayerId next = nextAliveClassic(prev);
        if (next == kNoPlayer) {
            finalizeIfTerminal(events);
            return;
        }
        if (next <= prev) {
            state_.round++;
            finalizeIfTerminal(events);
            if (state_.isGameOver()) return;
            onRoundStartSkills(events);
        }
        state_.currentPlayer = next;
    }

    state_.phase = TurnPhase::Start;
    state_.drawPhaseEntered = false;
    state_.pendingDraws = 0;
    state_.skipPlayPhase = false;
}

// ==================== 摸牌 / 判定 / 响应 ====================
std::optional<CardId> GameEngine::drawCardToHand(PlayerId pid, std::vector<GameEvent>& events) {
    if (!state_.isAlive(pid)) return std::nullopt;
    bool reshuffled = false;
    auto drawn = state_.zones.drawTopTo(CardLocation::hand(pid), state_.gameRng, &reshuffled);
    if (reshuffled) {
        emitEvent(events, EventType::SystemInfo, std::nullopt, std::nullopt, kNoCard,
                  static_cast<int>(state_.zones.drawPile().size()), "",
                  "弃牌堆重新洗入抽牌堆");
    }
    return drawn;
}

std::optional<CardId> GameEngine::drawJudgeCard(OptionalPlayerId subject, std::vector<GameEvent>& events) {
    auto slotOpt = state_.zones.allocateResolutionSlot();
    if (!slotOpt.has_value()) return std::nullopt;
    const CardLocation resLoc = CardLocation::inResolution(subject, *slotOpt);
    bool reshuffled = false;
    auto drawn = state_.zones.drawTopTo(resLoc, state_.gameRng, &reshuffled);
    if (reshuffled) {
        emitEvent(events, EventType::SystemInfo, std::nullopt, std::nullopt, kNoCard,
                  static_cast<int>(state_.zones.drawPile().size()), "",
                  "弃牌堆重新洗入抽牌堆");
    }
    if (!drawn.has_value()) return std::nullopt;
    // 判定牌展示后立即归入弃牌堆
    (void)state_.zones.moveCard(*drawn, resLoc, CardLocation::discardPile());
    return drawn;
}

std::optional<CardId> GameEngine::askResponseCard(PlayerId responder, const ResponseContext& ctx,
                                                  std::vector<GameEvent>& events) {
    if (!state_.isAlive(responder)) return std::nullopt;
    auto legal = listLegalResponses(state_, responder, ctx);
    if (legal.size() <= 1) return std::nullopt; // 仅剩 Decline

    GameCommand chosen{};
    chosen.type = CommandType::Decline;
    chosen.actor = responder;

    if (IAIPolicy* pol = policyFor(responder)) {
        const PlayerObservation obs = buildObservation(responder);
        const PolicyDecision dec = pol->decideResponse(obs, ctx, legal, rng_.aiPlayerRng[responder]);
        const bool isLegal = std::any_of(legal.begin(), legal.end(),
                                         [&](const GameCommand& c) { return c == dec.command; });
        chosen = isLegal ? dec.command : legal.back();
    } else {
        // 无外部策略时的保守内置默认：闪/桃/杀优先保命，无懈默认不乱交
        if (ctx.kind != ResponseKind::Wuxie) {
            chosen = legal.front();
        }
    }

    if (chosen.type == CommandType::Decline || !isValidCardId(chosen.cardId)) {
        return std::nullopt;
    }

    if (!state_.zones.moveCard(chosen.cardId, CardLocation::hand(responder), CardLocation::discardPile())) {
        return std::nullopt;
    }
    (void)events;
    return chosen.cardId;
}

bool GameEngine::askWuxieChain(OptionalPlayerId startFrom, PlayerId subject, CardId triggerCard,
                               bool helpTarget, std::vector<GameEvent>& events) {
    if (state_.isGameOver() || state_.playerCount <= 0) return false;
    const PlayerId start = (startFrom.has_value() && state_.isValidPlayer(*startFrom)) ? *startFrom : 1;
    PlayerId cur = start;
    for (int cnt = 0; cnt < state_.playerCount; ++cnt) {
        if (state_.isAlive(cur)) {
            ResponseContext ctx{};
            ctx.kind = ResponseKind::Wuxie;
            ctx.source = startFrom;
            ctx.subject = subject;
            ctx.triggerCard = triggerCard;
            ctx.wuxieHelpTarget = helpTarget;
            auto used = askResponseCard(cur, ctx, events);
            if (used.has_value()) {
                PlayerState& p = state_.player(cur);
                if (state_.config.mode == MatchMode::Classic && p.identity != ID_MP) {
                    if (helpTarget) p.revealedLoyal = true;
                    else            p.revealedRebel = true;
                }
                emitEvent(events, EventType::Wuxie, cur, subject, *used, 0, "无懈",
                          std::string(charName(p.character)) + " 打出无懈可击！");
                // 允许对手再反无懈（嵌套一次，避免无限递归栈深）
                if (askWuxieChain(cur, cur, *used, false, events)) {
                    return false;
                }
                return true;
            }
        }
        cur = static_cast<PlayerId>((cur % state_.playerCount) + 1);
    }
    return false;
}

// ==================== 伤害 / 流失体力 / 濒死 / 阵亡 ====================
void GameEngine::applyDamage(OptionalPlayerId source, PlayerId target, int baseDmg,
                             bool isFire, bool isThunder, bool isFriendlySplash,
                             std::vector<GameEvent>& events) {
    if (state_.isGameOver() || !state_.isAlive(target) || baseDmg <= 0) return;
    int dmg = baseDmg;
    onBeforeDamageSkills(source, target, dmg, events);
    if (dmg <= 0) return;

    PlayerState& tp = state_.player(target);
    tp.hp -= dmg;
    tp.damageTaken += dmg;
    if (source.has_value() && state_.isValidPlayer(*source)) {
        state_.player(*source).accumDamage += dmg;
        state_.player(*source).damageDealt += 1;
    }

    const bool splash = isFriendlySplash ||
                        (source.has_value() && *source != target && isAlly(state_, *source, target));
    emitEvent(events, EventType::Damage, source, target, kNoCard, dmg,
              isFire ? "火伤" : (isThunder ? "雷伤" : ""),
              std::string(charName(tp.character)) + " 受到 " + std::to_string(dmg) +
              " 点伤害（HP:" + std::to_string(tp.hp) + "）",
              splash);

    // 脆皮猪受伤摸牌（每回合限 2 次）
    if (isCuipi(tp.character) && tp.skillDraws < 2 && tp.alive) {
        if (auto c = drawCardToHand(target, events); c.has_value()) {
            tp.skillDraws++;
            emitEvent(events, EventType::SkillTrigger, target, std::nullopt, *c, 1, "脆皮",
                      "脆皮猪受伤摸 1 张牌");
        }
    }

    // 记录连锁伙伴并在本次伤害处理完濒死后传播
    const OptionalPlayerId chainPartner = tp.chainedWith;
    if (chainPartner.has_value()) {
        tp.chainedWith = std::nullopt;
        if (state_.isValidPlayer(*chainPartner)) {
            state_.player(*chainPartner).chainedWith = std::nullopt;
        }
    }

    if (tp.hp <= 0) {
        resolveDying(target, source, events);
    }

    // 铁索连环传导（1点连锁伤害，标记 isFriendlySplash）
    if (!state_.isGameOver() && chainPartner.has_value() &&
        *chainPartner != target && state_.isAlive(*chainPartner)) {
        const bool chainSplash = source.has_value() && isAlly(state_, *source, *chainPartner);
        emitEvent(events, EventType::ChainLink, target, *chainPartner, kNoCard, 1, "铁索连环",
                  std::string(charName(state_.player(*chainPartner).character)) + " 受到连锁传导伤害",
                  chainSplash);
        applyDamage(source, *chainPartner, 1, isFire, isThunder, chainSplash, events);
    }

    finalizeIfTerminal(events);
}

void GameEngine::loseHp(PlayerId target, int amount, OptionalPlayerId source,
                        std::vector<GameEvent>& events) {
    if (state_.isGameOver() || !state_.isAlive(target) || amount <= 0) return;
    PlayerState& tp = state_.player(target);
    tp.hp -= amount;
    emitEvent(events, EventType::LoseHp, source, target, kNoCard, amount, "",
              std::string(charName(tp.character)) + " 失去 " + std::to_string(amount) +
              " 点体力（HP:" + std::to_string(tp.hp) + "）");
    if (tp.hp <= 0) {
        resolveDying(target, source, events);
    }
    finalizeIfTerminal(events);
}

void GameEngine::resolveDying(PlayerId dyingPid, OptionalPlayerId killer, std::vector<GameEvent>& events) {
    if (state_.isGameOver() || !state_.isAlive(dyingPid)) return;
    PlayerState& dp = state_.player(dyingPid);

    int guard = 0;
    while (dp.hp <= 0 && guard < 16) {
        guard++;
        bool saved = false;
        // 先自救，再顺时针向盟友求桃
        PlayerId cur = dyingPid;
        for (int stepCnt = 0; stepCnt < state_.playerCount; ++stepCnt) {
            if (state_.isAlive(cur)) {
                const bool willing = (cur == dyingPid) || isAlly(state_, cur, dyingPid);
                if (willing) {
                    ResponseContext ctx{};
                    ctx.kind = ResponseKind::DyingPeach;
                    ctx.source = killer;
                    ctx.subject = dyingPid;
                    auto peach = askResponseCard(cur, ctx, events);
                    if (peach.has_value()) {
                        int healAmt = 1;
                        if (cur == dyingPid && isTianyu(dp.character) && dp.firstPeach) {
                            healAmt = 2;
                            dp.firstPeach = false;
                        }
                        dp.hp = (std::min)(dp.hp + healAmt, dp.maxHp);
                        emitEvent(events, EventType::Heal, cur, dyingPid, *peach, healAmt,
                                  (cur == dyingPid) ? "自救" : "救友",
                                  std::string(charName(state_.player(cur).character)) + " 献桃救援 " +
                                  charName(dp.character) + "（HP:" + std::to_string(dp.hp) + "）");
                        // 舔芋猪奇数点♠当桃摸1
                        if (cur == dyingPid && isTianyu(dp.character) &&
                            cardType(*peach) != 'P' && cardSuit(*peach) == SUIT_SPADE &&
                            (cardRank(*peach) % 2 == 1)) {
                            (void)drawCardToHand(dyingPid, events);
                        }
                        saved = true;
                        break;
                    }
                }
            }
            cur = static_cast<PlayerId>((cur % state_.playerCount) + 1);
        }
        if (!saved) break;
    }

    if (dp.hp <= 0) {
        handlePlayerDeath(killer, dyingPid, events);
    }
}

void GameEngine::handlePlayerDeath(OptionalPlayerId killer, PlayerId dead, std::vector<GameEvent>& events) {
    if (!state_.isAlive(dead)) return;

    PlayerState& d = state_.player(dead);
    d.alive = false;
    d.hp = 0;
    d.wineBuff = false;
    d.killUsed = 0;
    d.cannotKill = false;
    d.revealedLoyal = d.revealedRebel = d.markedAntiMp = false;

    if (killer.has_value() && state_.isValidPlayer(*killer) && *killer != dead) {
        state_.player(*killer).accumKills++;
    }

    // 断开连锁
    if (d.chainedWith.has_value()) {
        if (state_.isValidPlayer(*d.chainedWith)) {
            state_.player(*d.chainedWith).chainedWith = std::nullopt;
        }
        d.chainedWith = std::nullopt;
    }

    emitEvent(events, EventType::Die, killer, dead, kNoCard, 0, "阵亡",
              std::string(charName(d.character)) + "（" + std::to_string(dead) + "号）阵亡！");

    // 弃置死者全部手牌、装备、判定区牌
    while (!state_.zones.hand(dead).empty()) {
        const CardId c = state_.zones.hand(dead).front();
        (void)state_.zones.moveCard(c, CardLocation::hand(dead), CardLocation::discardPile());
    }
    for (uint8_t s = 0; s < kEquipSlotCount; ++s) {
        const CardId c = state_.zones.equipSlot(dead, s);
        if (c != kNoCard) {
            (void)state_.zones.moveCard(c, CardLocation::equip(dead, s), CardLocation::discardPile());
        }
    }
    for (uint8_t s = 0; s < kDelayedSlotCount; ++s) {
        const CardId c = state_.zones.delayedSlot(dead, s);
        if (c != kNoCard) {
            (void)state_.zones.moveCard(c, CardLocation::delayed(dead, s), CardLocation::discardPile());
        }
    }

    // 亡语技能（脆皮猪爆金币）
    onPlayerDyingSkill(killer, dead, events);

    // 仅经典身份模式触发击杀反贼奖牌 / 主猪杀忠惩罚（修复 B-10）
    if (state_.config.mode == MatchMode::Classic &&
        killer.has_value() && state_.isAlive(*killer) && *killer != dead) {
        if (d.identity == ID_FP) {
            for (int k = 0; k < 3; ++k) (void)drawCardToHand(*killer, events);
            emitEvent(events, EventType::Draw, *killer, std::nullopt, kNoCard, 3, "赏金",
                      "击杀反猪奖励摸 3 张牌");
        } else if (d.identity == ID_ZP && state_.player(*killer).identity == ID_MP) {
            const PlayerId mp = *killer;
            while (!state_.zones.hand(mp).empty()) {
                const CardId c = state_.zones.hand(mp).front();
                (void)state_.zones.moveCard(c, CardLocation::hand(mp), CardLocation::discardPile());
            }
            for (uint8_t s = 0; s < kEquipSlotCount; ++s) {
                const CardId c = state_.zones.equipSlot(mp, s);
                if (c != kNoCard) {
                    (void)state_.zones.moveCard(c, CardLocation::equip(mp, s), CardLocation::discardPile());
                }
            }
            emitEvent(events, EventType::Discard, mp, std::nullopt, kNoCard, 0, "错杀忠良",
                      "主猪错杀忠猪，弃置全部手牌与装备！");
        }
    }

    applyDeathReplaceIfNeeded(events);
    finalizeIfTerminal(events);
}

// ==================== 显式命令提交与单步推进 ====================
CommandResult GameEngine::applyCommand(const GameCommand& cmd) {
    CommandResult res{};
    if (cmd.type == CommandType::StepPhase) {
        return step();
    }

    const RejectReason reason = validateCommand(state_, cmd);
    if (reason != RejectReason::None) {
        res.outcome = ActionOutcome::Rejected;
        res.rejectReason = reason;
        return res;
    }

    state_.totalSteps++;
    if (state_.config.recordReplay) {
        replay_.commands.push_back({ state_.totalSteps, cmd, false });
    }

    if (cmd.type == CommandType::EndPlayPhase) {
        state_.phase = TurnPhase::End;
        res.outcome = ActionOutcome::Applied;
        return res;
    }

    if (cmd.type == CommandType::UseSkill) {
        res.outcome = executeUseSkill(cmd, res.events);
    } else if (cmd.type == CommandType::PlayCard) {
        res.outcome = executePlayCard(cmd, res.events);
    }

    if (!state_.isGameOver() && !state_.isAlive(state_.currentPlayer)) {
        advanceToNextPlayer(res.events);
    }
    finalizeIfTerminal(res.events);
    if (!state_.isGameOver() && state_.totalSteps >= state_.config.maxSteps) {
        abortByStepCap(res.events);
    }
    return res;
}

CommandResult GameEngine::step() {
    CommandResult res{};
    if (state_.isGameOver()) {
        res.outcome = ActionOutcome::Rejected;
        res.rejectReason = RejectReason::GameAlreadyOver;
        return res;
    }

    state_.totalSteps++;
    if (state_.totalSteps >= state_.config.maxSteps) {
        abortByStepCap(res.events);
        res.outcome = ActionOutcome::Applied;
        return res;
    }

    if (!state_.isAlive(state_.currentPlayer)) {
        advanceToNextPlayer(res.events);
        res.outcome = ActionOutcome::Applied;
        return res;
    }

    const PlayerId cur = state_.currentPlayer;

    if (state_.phase == TurnPhase::Start) {
        emitEvent(res.events, EventType::TurnStart, cur, std::nullopt, kNoCard, 0, "",
                  "── " + std::string(charName(state_.player(cur).character)) +
                  "（" + std::to_string(cur) + "号）回合开始 ──");
        onTurnStartSkills(cur, res.events);
        if (state_.isGameOver()) { res.outcome = ActionOutcome::Applied; return res; }
        if (!state_.isAlive(cur)) {
            advanceToNextPlayer(res.events);
            res.outcome = ActionOutcome::Applied;
            return res;
        }

        // 判定阶段置于摸牌之前（修复 B-06：兵粮寸断跳过摸牌而非出牌）
        state_.drawPhaseEntered = false;
        state_.pendingDraws = 2;
        state_.skipPlayPhase = false;
        processDelayedJudgements(cur, res.events);
        if (state_.isGameOver()) { res.outcome = ActionOutcome::Applied; return res; }
        if (!state_.isAlive(cur)) {
            advanceToNextPlayer(res.events);
            res.outcome = ActionOutcome::Applied;
            return res;
        }

        state_.phase = (state_.pendingDraws > 0) ? TurnPhase::Draw
                                                 : (state_.skipPlayPhase ? TurnPhase::End : TurnPhase::Play);
        res.outcome = ActionOutcome::Applied;
        return res;
    }

    if (state_.phase == TurnPhase::Draw) {
        // 仅在首次进入摸牌阶段时触发一次摸牌技能（修复 B-05：打工猪不再连偷3次）
        if (!state_.drawPhaseEntered) {
            state_.drawPhaseEntered = true;
            onDrawPhaseSkills(cur, state_.pendingDraws, res.events);
            if (state_.isGameOver()) { res.outcome = ActionOutcome::Applied; return res; }
        }
        if (state_.pendingDraws > 0) {
            state_.pendingDraws--;
            auto drawn = drawCardToHand(cur, res.events);
            if (drawn.has_value()) {
                emitEvent(res.events, EventType::Draw, cur, std::nullopt, *drawn, 1, "",
                          std::string(charName(state_.player(cur).character)) + " 摸牌：" + cardName(*drawn));
            } else {
                state_.pendingDraws = 0; // 两堆均空，安全停止
            }
            if (state_.pendingDraws == 0) {
                state_.phase = state_.skipPlayPhase ? TurnPhase::End : TurnPhase::Play;
            }
            res.outcome = ActionOutcome::Applied;
            return res;
        }
        state_.phase = state_.skipPlayPhase ? TurnPhase::End : TurnPhase::Play;
        res.outcome = ActionOutcome::Applied;
        return res;
    }

    if (state_.phase == TurnPhase::Play) {
        auto legal = listLegalPlayCommands(state_, cur);
        if (legal.size() <= 1) {
            state_.phase = TurnPhase::End;
            res.outcome = ActionOutcome::Applied;
            return res;
        }

        PolicyDecision dec{};
        dec.command.type = CommandType::EndPlayPhase;
        dec.command.actor = cur;

        if (IAIPolicy* pol = policyFor(cur)) {
            const PlayerObservation obs = buildObservation(cur);
            dec = pol->decidePlay(obs, legal, rng_.aiPlayerRng[cur]);
            const bool validChoice = std::any_of(legal.begin(), legal.end(),
                                                 [&](const GameCommand& c) { return c == dec.command; });
            if (!validChoice) {
                dec.command = legal.back(); // EndPlayPhase 兜底
            }
        } else {
            // 无策略时的安全最小默认：顺序选首个非 End 动作
            dec.command = legal.front();
        }

        if (state_.config.recordReplay) {
            replay_.commands.push_back({ state_.totalSteps, dec.command, dec.hitTimeFuse });
        }

        if (dec.command.type == CommandType::EndPlayPhase) {
            state_.phase = TurnPhase::End;
            res.outcome = ActionOutcome::Applied;
            return res;
        }

        if (dec.command.type == CommandType::UseSkill) {
            res.outcome = executeUseSkill(dec.command, res.events);
        } else {
            res.outcome = executePlayCard(dec.command, res.events);
        }

        // 注意：ActionOutcome::Negated 不提前结束出牌阶段（修复 B-04）
        if (!state_.isGameOver() && !state_.isAlive(cur)) {
            advanceToNextPlayer(res.events);
        }
        finalizeIfTerminal(res.events);
        return res;
    }

    // TurnPhase::End
    {
        PlayerState& cp = state_.player(cur);
        cp.wineBuff = false;
        onTurnEndSkills(cur, res.events);
        if (state_.isGameOver()) { res.outcome = ActionOutcome::Applied; return res; }

        if (cp.alive && cp.hp > 0) {
            int handLimit = cp.hp + (hasArmorNamed(state_, cur, "木牛流马") ? 1 : 0);
            int extraDiscard = isQimo(cp.character) ? 1 : 0; // 期末猪「崩溃」额外弃 1 张
            const int curHand = static_cast<int>(state_.zones.hand(cur).size());
            int toDrop = (curHand > handLimit) ? (curHand - handLimit) : 0;
            toDrop += extraDiscard;
            if (toDrop > curHand) toDrop = curHand;

            if (toDrop > 0) {
                for (int k = 0; k < toDrop && !state_.zones.hand(cur).empty(); ++k) {
                    const auto& h = state_.zones.hand(cur);
                    const size_t ri = static_cast<size_t>(randBounded(state_.gameRng, h.size()));
                    const CardId dropCard = h[ri];
                    (void)state_.zones.moveCard(dropCard, CardLocation::hand(cur), CardLocation::discardPile());
                }
                emitEvent(res.events, EventType::Discard, cur, std::nullopt, kNoCard, toDrop, "",
                          std::string(charName(cp.character)) + " 弃置 " + std::to_string(toDrop) + " 张手牌");
                if (isQimo(cp.character) && state_.zones.hand(cur).empty() && cp.hp < cp.maxHp) {
                    cp.hp = (std::min)(cp.hp + 1, cp.maxHp);
                    emitEvent(res.events, EventType::Heal, cur, cur, kNoCard, 1, "崩溃",
                              "期末猪崩溃清手牌，回复 1 点体力");
                }
            }
        }

        emitEvent(res.events, EventType::TurnEnd, cur, std::nullopt, kNoCard, 0, "",
                  "── " + std::string(charName(cp.character)) + " 回合结束 ──");
        advanceToNextPlayer(res.events);
        res.outcome = ActionOutcome::Applied;
        return res;
    }
}

// ==================== 视图构建（PlayerObservation 严格视野隔离 / GameSnapshot 只读快照） ====================
PlayerObservation GameEngine::buildObservation(PlayerId viewerId) const {
    PlayerObservation obs{};
    obs.mode = state_.config.mode;
    obs.round = state_.round;
    obs.maxRounds = state_.config.maxRounds;
    obs.phase = state_.phase;
    obs.viewerId = viewerId;
    obs.playerCount = state_.playerCount;
    obs.drawPileCount = static_cast<int>(state_.zones.drawPile().size());
    obs.redSlots = state_.redSlots;
    obs.blueSlots = state_.blueSlots;

    if (state_.isValidPlayer(viewerId)) {
        const PlayerState& vp = state_.player(viewerId);
        obs.viewerIdentity = vp.identity;
        obs.viewerTeam = vp.team;
        const auto& h = state_.zones.hand(viewerId);
        obs.viewerHand.assign(h.begin(), h.end());
    }

    const auto& disc = state_.zones.discardPile();
    obs.publicDiscardPile.assign(disc.begin(), disc.end());

    obs.players.reserve(static_cast<size_t>(state_.playerCount));
    for (int i = 1; i <= state_.playerCount; ++i) {
        const PlayerId pid = static_cast<PlayerId>(i);
        const PlayerState& p = state_.player(pid);
        PlayerPublicView pv{};
        pv.id = p.id;
        pv.team = p.team;
        pv.teamSlot = p.teamSlot;
        pv.character = p.character;
        pv.alive = p.alive;
        pv.flipped = p.flipped;
        pv.hp = p.hp;
        pv.maxHp = p.maxHp;
        pv.handCount = static_cast<int>(state_.zones.hand(pid).size());
        pv.weapon = state_.zones.equipSlot(pid, kEquipSlotWeapon);
        pv.armor = state_.zones.equipSlot(pid, kEquipSlotArmor);
        pv.mountP1 = state_.zones.equipSlot(pid, kEquipSlotMountP1);
        pv.mountM1 = state_.zones.equipSlot(pid, kEquipSlotMountM1);
        pv.delayed = state_.zones.delayedSlot(pid, kDelayedSlotPrimary);
        pv.wineBuff = p.wineBuff;
        pv.cannotKill = p.cannotKill;
        pv.chainedWith = p.chainedWith;
        pv.isLord = (state_.config.mode == MatchMode::Classic && p.identity == ID_MP);
        pv.revealedLoyal = p.revealedLoyal;
        pv.revealedRebel = p.revealedRebel;
        pv.markedAntiMp = p.markedAntiMp;
        pv.killUsed = p.killUsed;
        pv.turnCount = p.turnCount;
        pv.damageDealt = p.damageDealt;
        pv.skillDraws = p.skillDraws;
        pv.firstPeach = p.firstPeach;
        pv.shijiahaoUsed = p.shijiahaoUsed;
        pv.jiaxinUsed = p.jiaxinUsed;
        pv.qingjiaUsed = p.qingjiaUsed;
        pv.alarmUsed = p.alarmUsed;
        obs.players.push_back(pv);

        obs.attackRanges[pid] = attackRange(state_, pid);
        for (int j = 1; j <= state_.playerCount; ++j) {
            obs.distanceMatrix[pid][j] = computeDistance(state_, pid, static_cast<PlayerId>(j));
        }
    }
    return obs;
}

GameSnapshot GameEngine::buildSnapshot() const {
    GameSnapshot snap{};
    snap.matchId = state_.config.matchId;
    snap.mode = state_.config.mode;
    snap.masterSeed = state_.config.masterSeed;
    snap.round = state_.round;
    snap.maxRounds = state_.config.maxRounds;
    snap.totalSteps = state_.totalSteps;
    snap.phase = state_.phase;
    snap.currentPlayer = state_.currentPlayer;
    snap.termination = state_.termination;
    snap.isDraw = state_.result.isDraw;
    snap.winnerTeam = state_.result.winnerTeam;
    snap.resultText = state_.result.winnerLabel;
    snap.drawPileSize = static_cast<int>(state_.zones.drawPile().size());
    snap.discardPileSize = static_cast<int>(state_.zones.discardPile().size());
    for (size_t i = 0; i < 3 && i < state_.zones.drawPile().size(); ++i) {
        snap.pilePreview.push_back(state_.zones.drawPile()[i]);
    }
    snap.redSlots = state_.redSlots;
    snap.blueSlots = state_.blueSlots;
    snap.recentLog = state_.recentLog;

    const PlayerObservation baseObs = buildObservation(state_.currentPlayer);
    snap.players.reserve(static_cast<size_t>(state_.playerCount));
    for (int i = 1; i <= state_.playerCount; ++i) {
        const PlayerId pid = static_cast<PlayerId>(i);
        const PlayerState& p = state_.player(pid);
        PlayerSnapshotView sv{};
        sv.pub = baseObs.players[static_cast<size_t>(i - 1)];
        sv.identity = p.identity;
        const auto& h = state_.zones.hand(pid);
        sv.hand.assign(h.begin(), h.end());
        sv.accumKills = p.accumKills;
        sv.accumDamage = p.accumDamage;
        sv.accumCards = p.accumCards;
        sv.accumRounds = p.accumRounds;
        snap.players.push_back(std::move(sv));
    }
    return snap;
}

} // namespace pig
