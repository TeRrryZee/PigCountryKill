#include "ai/ai_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace pig {

namespace {

int64_t steadyNowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

void initBeliefs(std::array<IdentityBelief, kMaxPlayers + 1>& beliefs, int playerCount) {
    for (auto& b : beliefs) {
        b = IdentityBelief{ 0.40, 0.48, 0.12 };
    }
    if (playerCount % 2 == 0) {
        for (auto& b : beliefs) {
            b = IdentityBelief{ 0.45, 0.55, 0.0 };
        }
    }
    beliefs[1] = IdentityBelief{ 1.0, 0.0, 0.0 }; // 1号主猪公开
}

void updateBeliefFromPublicEvent(std::array<IdentityBelief, kMaxPlayers + 1>& beliefs, const GameEvent& ev) {
    if (!ev.actor.has_value() || *ev.actor < 1 || *ev.actor > kMaxPlayers) return;
    const PlayerId actor = *ev.actor;
    if (actor == 1) return; // 主猪固定

    auto& b = beliefs[actor];
    const bool hostile = (ev.type == EventType::PlayKill || ev.type == EventType::Duel ||
                          ev.type == EventType::Dismantle || ev.type == EventType::Steal ||
                          ev.type == EventType::FireAttack || ev.type == EventType::DelayedPlace);

    if (hostile && ev.target.has_value() && *ev.target >= 1 && *ev.target <= kMaxPlayers) {
        const PlayerId tgt = *ev.target;
        if (tgt == 1) {
            // 主动攻击主猪：极大概率反贼
            b.pLoyal *= 0.10;
            b.pRebel *= 2.50;
            b.pSpy *= 0.85;
            b.normalize();
        } else if (beliefs[tgt].pRebel > 0.70) {
            // 主动攻击明确反贼：偏忠或内奸
            b.pLoyal *= 1.65;
            b.pRebel *= 0.45;
            b.pSpy *= 1.25;
            b.normalize();
        } else if (beliefs[tgt].pLoyal > 0.70) {
            b.pLoyal *= 0.55;
            b.pRebel *= 1.60;
            b.normalize();
        }
    } else if (ev.type == EventType::Heal && ev.target.has_value() && *ev.target == 1) {
        b.pLoyal *= 2.20;
        b.pRebel *= 0.15;
        b.pSpy *= 1.20;
        b.normalize();
    } else if (ev.type == EventType::Wuxie && ev.target.has_value() && *ev.target == 1) {
        b.pLoyal *= 1.50;
        b.pRebel *= 0.65;
        b.normalize();
    }
}

double cardHandWeight(CardId c) {
    switch (cardType(c)) {
        case 'P': return 7.5;
        case 'J': return 5.5;
        case 'C': return 6.0;
        case 'K': return cardIsFire(c) || cardIsThunder(c) ? 4.2 : 3.4;
        case 'D': return 2.8;
        case 'Z': return 3.2;
        case 'S': return 5.0;
        case 'G': return 4.4;
        case 'N':
        case 'W': return 4.8;
        case 'F': return 3.6;
        case 'L':
        case 'U': return 4.6;
        case 'R': return 3.8;
        case 'E': return 4.0;
        default:  return 2.0;
    }
}

double equipValue(const SimPlayer& p) {
    double v = 0.0;
    if (p.weapon != kNoCard) {
        v += 3.5 + cardDef(p.weapon).range * 1.1;
        if (std::strcmp(cardName(p.weapon), "诸葛连弩") == 0) v += 5.0;
        if (std::strcmp(cardName(p.weapon), "青釭剑") == 0) v += 2.5;
    }
    if (p.armor != kNoCard) {
        v += 4.5;
        if (std::strcmp(cardName(p.armor), "八卦阵") == 0 || std::strcmp(cardName(p.armor), "仁王盾") == 0) {
            v += 2.0;
        }
    }
    if (p.mountP1 != kNoCard) v += 3.5;
    if (p.mountM1 != kNoCard) v += 2.8;
    return v;
}

double characterSkillModifier(const SimPlayer& p) {
    const auto& def = charDef(p.character);
    double mod = def.skillCount * 1.4 - def.negLockCount * 1.6;
    if (isCuipi(p.character)) mod -= 2.0;   // 受击+1伤，残血极脆弱
    if (isDaoyuan(p.character)) mod += 2.5; // 稳定过牌+无视距离
    if (isTianyu(p.character)) mod += 2.0;  // 强回复
    if (isKunkun(p.character) && p.flipped) mod += 2.2;
    return mod;
}

bool shouldUseWuxieGeneric(const PlayerObservation& obs,
                           const ResponseContext& ctx,
                           const std::array<IdentityBelief, kMaxPlayers + 1>& beliefs) {
    const PlayerPublicView* subj = nullptr;
    for (const auto& p : obs.players) {
        if (p.id == ctx.subject) { subj = &p; break; }
    }
    if (!subj || !subj->alive) return false;

    if (obs.mode == MatchMode::TeamBattle) {
        const bool sameTeam = (subj->team == obs.viewerTeam);
        return ctx.wuxieHelpTarget ? sameTeam : !sameTeam;
    }

    // Classic 模式：基于己方身份与公开信念决策（不窥视真实身份）
    const Identity me = obs.viewerIdentity;
    if (ctx.subject == obs.viewerId) {
        return ctx.wuxieHelpTarget; // 帮自己永远交，反自己不交
    }

    const IdentityBelief& b = beliefs[ctx.subject];
    bool subjIsFriend = false;
    bool subjIsEnemy = false;
    if (me == ID_MP || me == ID_ZP) {
        subjIsFriend = subj->isLord || subj->revealedLoyal || (b.pLoyal > 0.65);
        subjIsEnemy  = subj->revealedRebel || subj->markedAntiMp || (b.pRebel > 0.65);
    } else if (me == ID_FP) {
        subjIsFriend = subj->revealedRebel || (b.pRebel > 0.65);
        subjIsEnemy  = subj->isLord || subj->revealedLoyal || (b.pLoyal > 0.65);
    } else {
        // 内奸：只在帮主公保命或压制明显优势方时交无懈，绝不乱交
        if (subj->isLord && subj->hp <= 2 && ctx.wuxieHelpTarget) return true;
        return false;
    }

    return ctx.wuxieHelpTarget ? subjIsFriend : subjIsEnemy;
}

} // namespace

// ==================== SimState ====================
SimState SimState::fromObservation(const PlayerObservation& obs) {
    SimState s{};
    s.mode = obs.mode;
    s.round = obs.round;
    s.maxRounds = obs.maxRounds;
    s.viewerId = obs.viewerId;
    s.viewerIdentity = obs.viewerIdentity;
    s.viewerTeam = obs.viewerTeam;
    s.playerCount = obs.playerCount;
    s.viewerHand = obs.viewerHand;
    s.distanceMatrix = obs.distanceMatrix;
    s.attackRanges = obs.attackRanges;

    s.players.reserve(obs.players.size());
    for (const auto& pv : obs.players) {
        SimPlayer sp{};
        sp.id = pv.id;
        sp.team = pv.team;
        sp.teamSlot = pv.teamSlot;
        sp.character = pv.character;
        sp.alive = pv.alive;
        sp.flipped = pv.flipped;
        sp.hp = pv.hp;
        sp.maxHp = pv.maxHp;
        sp.unknownHandCount = pv.handCount;
        sp.weapon = pv.weapon;
        sp.armor = pv.armor;
        sp.mountP1 = pv.mountP1;
        sp.mountM1 = pv.mountM1;
        sp.delayed = pv.delayed;
        sp.wineBuff = pv.wineBuff;
        sp.cannotKill = pv.cannotKill;
        sp.chainedWith = pv.chainedWith;
        sp.isLord = pv.isLord;
        sp.revealedLoyal = pv.revealedLoyal;
        sp.revealedRebel = pv.revealedRebel;
        sp.markedAntiMp = pv.markedAntiMp;
        sp.killUsed = pv.killUsed;
        sp.turnCount = pv.turnCount;
        sp.damageDealt = pv.damageDealt;
        sp.firstPeach = pv.firstPeach;
        sp.shijiahaoUsed = pv.shijiahaoUsed;
        sp.jiaxinUsed = pv.jiaxinUsed;
        sp.qingjiaUsed = pv.qingjiaUsed;
        sp.alarmUsed = pv.alarmUsed;
        s.players.push_back(sp);
    }
    return s;
}

const SimPlayer* SimState::findPlayer(PlayerId pid) const {
    if (pid < 1 || static_cast<size_t>(pid - 1) >= players.size()) return nullptr;
    return &players[static_cast<size_t>(pid - 1)];
}

SimPlayer* SimState::findPlayer(PlayerId pid) {
    if (pid < 1 || static_cast<size_t>(pid - 1) >= players.size()) return nullptr;
    return &players[static_cast<size_t>(pid - 1)];
}

int SimState::distance(PlayerId a, PlayerId b) const {
    if (a < 1 || a > kMaxPlayers || b < 1 || b > kMaxPlayers) return 99;
    return distanceMatrix[a][b];
}

int SimState::attackRange(PlayerId pid) const {
    if (pid < 1 || pid > kMaxPlayers) return 1;
    return attackRanges[pid];
}

bool SimState::isTeamAlly(PlayerId a, PlayerId b) const {
    const SimPlayer* pa = findPlayer(a);
    const SimPlayer* pb = findPlayer(b);
    if (!pa || !pb) return false;
    return pa->team != TeamId::None && pa->team == pb->team;
}

TerminalVerdict SimState::checkTerminal() const {
    TerminalVerdict v{};
    if (mode == MatchMode::TeamBattle) {
        int redAlive = 0, blueAlive = 0, redHp = 0, blueHp = 0;
        for (const auto& p : players) {
            if (!p.alive) continue;
            const int eff = (p.hp > 0) ? p.hp : 0;
            if (p.team == TeamId::Red) { redAlive++; redHp += eff; }
            else if (p.team == TeamId::Blue) { blueAlive++; blueHp += eff; }
        }
        if (redAlive == 0 && blueAlive == 0) {
            v.termination = MatchTermination::Normal; v.isDraw = true; v.winnerLabel = "平局"; return v;
        }
        if (redAlive == 0) {
            v.termination = MatchTermination::Normal; v.winnerTeam = TeamId::Blue; v.winnerLabel = "蓝队"; return v;
        }
        if (blueAlive == 0) {
            v.termination = MatchTermination::Normal; v.winnerTeam = TeamId::Red; v.winnerLabel = "红队"; return v;
        }
        if (round > maxRounds) {
            v.termination = MatchTermination::RoundLimit;
            if (redAlive > blueAlive || (redAlive == blueAlive && redHp > blueHp)) {
                v.winnerTeam = TeamId::Red; v.winnerLabel = "红队";
            } else if (blueAlive > redAlive || (blueAlive == redAlive && blueHp > redHp)) {
                v.winnerTeam = TeamId::Blue; v.winnerLabel = "蓝队";
            } else {
                v.isDraw = true; v.winnerLabel = "平局";
            }
        }
        return v;
    }

    // 经典模式仅基于公开可判定终局（主猪存亡与全灭）
    bool mpAlive = false;
    int totalAlive = 0;
    for (const auto& p : players) {
        if (!p.alive) continue;
        totalAlive++;
        if (p.isLord) mpAlive = true;
    }
    if (totalAlive == 0) {
        v.termination = MatchTermination::Normal; v.isDraw = true; v.winnerLabel = "平局";
    } else if (!mpAlive) {
        v.termination = MatchTermination::Normal; v.winnerLabel = "反猪";
    }
    return v;
}

void SimState::applyDeterministic(const GameCommand& cmd, bool forceHit, bool forceNegated) {
    SimPlayer* actor = findPlayer(cmd.actor);
    if (!actor || !actor->alive) return;

    auto consumeHandCard = [&](CardId cid) {
        if (cmd.actor == viewerId) {
            auto it = std::find(viewerHand.begin(), viewerHand.end(), cid);
            if (it != viewerHand.end()) viewerHand.erase(it);
        }
        if (actor->unknownHandCount > 0) actor->unknownHandCount--;
    };

    auto applySimDamage = [&](SimPlayer* src, SimPlayer* tgt, int baseDmg) {
        if (!tgt || !tgt->alive || baseDmg <= 0) return;
        int dmg = baseDmg;
        if (src && isZaoba(src->character) && src->turnCount >= 2 && src->damageDealt == 0) dmg += 1;
        if (isCuipi(tgt->character)) dmg += 1;
        tgt->hp -= dmg;
        if (src) src->damageDealt++;
        if (isCuipi(tgt->character) && tgt->alive) tgt->unknownHandCount++;
        if (tgt->hp <= 0) {
            tgt->alive = false;
            tgt->hp = 0;
        }
    };

    if (cmd.type == CommandType::UseSkill) {
        if (cmd.skill == SkillChoice::DaoyuanLeave && cmd.target.has_value()) {
            consumeHandCard(cmd.cardId);
            actor->qingjiaUsed = true;
            if (SimPlayer* tgt = findPlayer(*cmd.target)) {
                tgt->hp = (std::min)(tgt->hp + 1, tgt->maxHp);
                tgt->cannotKill = true;
            }
        } else if ((cmd.skill == SkillChoice::JiaxinDraw || cmd.skill == SkillChoice::JiaxinDiscard) &&
                   cmd.target.has_value()) {
            actor->jiaxinUsed = true;
            if (SimPlayer* tgt = findPlayer(*cmd.target)) {
                const bool isJH = isJiahao(tgt->character);
                if (cmd.skill == SkillChoice::JiaxinDraw || isJH) tgt->unknownHandCount++;
                if ((cmd.skill == SkillChoice::JiaxinDiscard || isJH) && tgt->unknownHandCount > 0) {
                    tgt->unknownHandCount--;
                }
            }
        } else if (cmd.skill == SkillChoice::ZaobaAlarm) {
            actor->alarmUsed = true;
        }
        return;
    }

    if (cmd.type != CommandType::PlayCard) return;

    consumeHandCard(cmd.cardId);
    const char nativeType = cardType(cmd.cardId);
    const char effType = (cmd.asType != 0) ? cmd.asType : nativeType;

    if (forceNegated) {
        if (effType == 'K') actor->killUsed++;
        return;
    }

    SimPlayer* tgt = cmd.target.has_value() ? findPlayer(*cmd.target) : nullptr;
    switch (effType) {
        case 'P': {
            int heal = (isTianyu(actor->character) && actor->firstPeach) ? 2 : 1;
            if (isTianyu(actor->character) && actor->firstPeach) actor->firstPeach = false;
            actor->hp = (std::min)(actor->hp + heal, actor->maxHp);
            if (isTianyu(actor->character) && nativeType != 'P' &&
                cardSuit(cmd.cardId) == SUIT_SPADE && (cardRank(cmd.cardId) % 2 == 1)) {
                actor->unknownHandCount++;
            }
            break;
        }
        case 'Z':
            actor->wineBuff = true;
            break;
        case 'E': {
            const EquipKind ek = cardEquipKind(cmd.cardId);
            if (ek == EquipKind::Weapon) {
                actor->weapon = cmd.cardId;
                attackRanges[actor->id] = (cardDef(cmd.cardId).range > 0) ? cardDef(cmd.cardId).range : 1;
            } else if (ek == EquipKind::Armor) {
                actor->armor = cmd.cardId;
                if (std::strcmp(cardName(cmd.cardId), "白银狮子") == 0 && actor->hp < actor->maxHp) {
                    actor->hp = (std::min)(actor->hp + 1, actor->maxHp);
                }
            } else if (ek == EquipKind::MountP1) {
                actor->mountP1 = cmd.cardId;
            } else if (ek == EquipKind::MountM1) {
                actor->mountM1 = cmd.cardId;
            }
            break;
        }
        case 'K':
            actor->killUsed++;
            if (tgt && tgt->alive) {
                if (forceHit) {
                    int dmg = 1;
                    if (actor->wineBuff) { dmg += 1; actor->wineBuff = false; }
                    if (actor->weapon != kNoCard && std::strcmp(cardName(actor->weapon), "古锭刀") == 0 &&
                        tgt->unknownHandCount == 0) dmg += 1;
                    if (cardIsFire(cmd.cardId) && tgt->armor != kNoCard &&
                        std::strcmp(cardName(tgt->armor), "藤甲") == 0) dmg += 1;
                    applySimDamage(actor, tgt, dmg);
                    if (isEe(actor->character) && nativeType == 'P' && actor->hp < actor->maxHp) {
                        actor->hp = (std::min)(actor->hp + 1, actor->maxHp);
                    }
                } else {
                    if (tgt->unknownHandCount > 0) tgt->unknownHandCount--;
                }
            }
            break;
        case 'F':
            if (tgt && tgt->alive) {
                if (forceHit) applySimDamage(actor, tgt, 1);
                else          applySimDamage(tgt, actor, 1);
            }
            break;
        case 'G':
            if (tgt && tgt->alive) {
                if (tgt->weapon != kNoCard) tgt->weapon = kNoCard;
                else if (tgt->armor != kNoCard) tgt->armor = kNoCard;
                else if (tgt->mountP1 != kNoCard) tgt->mountP1 = kNoCard;
                else if (tgt->mountM1 != kNoCard) tgt->mountM1 = kNoCard;
                else if (tgt->unknownHandCount > 0) tgt->unknownHandCount--;
            }
            break;
        case 'S':
            if (tgt && tgt->alive) {
                if (tgt->unknownHandCount > 0) {
                    tgt->unknownHandCount--;
                    actor->unknownHandCount++;
                } else if (tgt->weapon != kNoCard) {
                    tgt->weapon = kNoCard;
                    actor->unknownHandCount++;
                }
            }
            break;
        case 'C':
            actor->unknownHandCount += 2;
            break;
        case 'Y':
            for (auto& p : players) {
                if (p.alive && p.hp < p.maxHp) p.hp++;
            }
            break;
        case 'H':
            for (auto& p : players) {
                if (p.alive) p.unknownHandCount++;
            }
            break;
        case 'L':
        case 'U':
            if (tgt) tgt->delayed = cmd.cardId;
            break;
        case 'T':
            actor->delayed = cmd.cardId;
            break;
        case 'R':
            if (tgt && tgt->alive) {
                if (forceHit) applySimDamage(actor, tgt, 1);
                else if (tgt->unknownHandCount > 0) tgt->unknownHandCount--;
            }
            break;
        case 'V':
            if (tgt && cmd.secondaryTarget.has_value()) {
                if (SimPlayer* t2 = findPlayer(*cmd.secondaryTarget)) {
                    tgt->chainedWith = t2->id;
                    t2->chainedWith = tgt->id;
                }
            }
            break;
        case 'B':
            if (tgt && tgt->weapon != kNoCard) {
                if (forceHit && cmd.secondaryTarget.has_value()) {
                    applySimDamage(tgt, findPlayer(*cmd.secondaryTarget), 1);
                } else {
                    tgt->weapon = kNoCard;
                    actor->unknownHandCount++;
                }
            }
            break;
        default:
            break;
    }
}

// ==================== 1. RandomPolicy ====================
PolicyMetadata RandomPolicy::metadata() const {
    return { "Random", 1, { 0, 1, 0, true } };
}

PolicyDecision RandomPolicy::decidePlay(const PlayerObservation& /*obs*/,
                                        const std::vector<GameCommand>& legalCmds,
                                        std::mt19937_64& aiRng) {
    PolicyDecision d{};
    d.nodesVisited = 1;
    if (legalCmds.empty()) return d;
    const size_t idx = static_cast<size_t>(randBounded(aiRng, legalCmds.size()));
    d.command = legalCmds[idx];
    return d;
}

PolicyDecision RandomPolicy::decideResponse(const PlayerObservation& /*obs*/,
                                            const ResponseContext& ctx,
                                            const std::vector<GameCommand>& legalResponses,
                                            std::mt19937_64& aiRng) {
    PolicyDecision d{};
    d.nodesVisited = 1;
    if (legalResponses.empty()) return d;
    if (ctx.kind == ResponseKind::DyingPeach && legalResponses.size() > 1) {
        d.command = legalResponses.front();
        return d;
    }
    const size_t idx = static_cast<size_t>(randBounded(aiRng, legalResponses.size()));
    d.command = legalResponses[idx];
    return d;
}

// ==================== 2. HeuristicPolicy ====================
PolicyMetadata HeuristicPolicy::metadata() const {
    return { "Heuristic", 1, { 1, 32, 0, true } };
}

void HeuristicPolicy::resetMatch(MatchMode /*mode*/, int playerCount) {
    initBeliefs(beliefs_, playerCount);
}

void HeuristicPolicy::onPublicEvent(const GameEvent& ev) {
    updateBeliefFromPublicEvent(beliefs_, ev);
}

double HeuristicPolicy::evaluateTeamState(const SimState& sim, TeamId perspectiveTeam) {
    const TerminalVerdict tv = sim.checkTerminal();
    if (tv.termination != MatchTermination::Ongoing) {
        if (tv.isDraw) return 0.0;
        return (tv.winnerTeam == perspectiveTeam) ? 1000.0 : -1000.0;
    }

    double myScore = 0.0;
    double oppScore = 0.0;

    for (const auto& p : sim.players) {
        if (!p.alive) continue;
        // 6 维显式团队评分：有效体力 + 存活人数 + 手牌价值 + 装备价值 + 技能修正 + 站位/减益
        double unit = 28.0; // 存活人数基分
        const double hpFrac = (p.maxHp > 0) ? static_cast<double>(p.hp) / p.maxHp : 0.0;
        unit += p.hp * 12.0 + hpFrac * 10.0;
        if (p.hp == 1) unit -= 7.0; // 濒死脆弱惩罚

        if (p.id == sim.viewerId) {
            // 超过当前体力上限的多余手牌会在弃牌阶段被迫弃置，只按极低残值计分；
            // 同时计入模拟中通过无中生有/顺手牵羊/五谷丰登新摸到的未知牌数（extraDrawn）
            const int cap = (std::max)(1, p.hp + (p.armor != kNoCard && std::strcmp(cardName(p.armor), "木牛流马") == 0 ? 1 : 0));
            std::vector<double> wts;
            const int extraDrawn = (std::max)(0, p.unknownHandCount - static_cast<int>(sim.viewerHand.size()));
            wts.reserve(sim.viewerHand.size() + static_cast<size_t>(extraDrawn));
            for (CardId c : sim.viewerHand) wts.push_back(cardHandWeight(c));
            for (int e = 0; e < extraDrawn; ++e) wts.push_back(4.8);
            std::sort(wts.begin(), wts.end(), std::greater<double>());
            for (size_t i = 0; i < wts.size(); ++i) {
                unit += (static_cast<int>(i) < cap) ? wts[i] : (wts[i] * 0.20);
            }
        } else {
            const int cap = (std::max)(1, p.hp);
            const int kept = (std::min)(p.unknownHandCount, cap);
            const int excess = (std::max)(0, p.unknownHandCount - cap);
            unit += kept * 3.8 + excess * 0.8;
        }
        unit += equipValue(p);
        unit += characterSkillModifier(p);
        if (p.cannotKill) unit -= 3.5;
        if (p.wineBuff) unit += 6.5;
        if (p.delayed != kNoCard) {
            const char dt = cardType(p.delayed);
            unit -= (dt == 'L') ? 13.0 : (dt == 'U' ? 10.5 : 5.5);
        }
        if (p.chainedWith.has_value()) unit -= 4.5;

        if (p.team == perspectiveTeam) myScore += unit;
        else oppScore += unit;
    }
    return myScore - oppScore;
}

double HeuristicPolicy::scoreCommandHeuristic(const PlayerObservation& obs,
                                              const UnknownPoolCounts& pool,
                                              const GameCommand& cmd,
                                              const std::array<IdentityBelief, kMaxPlayers + 1>& beliefs) {
    if (cmd.type == CommandType::EndPlayPhase) return 0.0;

    auto targetHostility = [&](PlayerId tid) -> double {
        const PlayerPublicView* tp = nullptr;
        for (const auto& p : obs.players) if (p.id == tid) { tp = &p; break; }
        if (!tp || !tp->alive) return -100.0;
        if (obs.mode == MatchMode::TeamBattle) {
            return (tp->team != obs.viewerTeam) ? 1.0 : -2.0;
        }
        const Identity me = obs.viewerIdentity;
        const IdentityBelief& b = beliefs[tid];
        if (me == ID_MP || me == ID_ZP) {
            if (tp->isLord || tp->revealedLoyal) return -2.0;
            if (tp->revealedRebel) return 1.3;
            if (tp->markedAntiMp) return 1.0;
            return b.pRebel * 1.1 + b.pSpy * 0.5 - b.pLoyal * 1.5;
        }
        if (me == ID_FP) {
            if (tp->isLord) return 1.7;
            if (tp->revealedLoyal) return 1.1;
            if (tp->revealedRebel) return -1.8;
            return b.pLoyal * 1.1 - b.pRebel * 1.4;
        }
        // 内奸：统计局势，打强侧、残局收割
        double loyalStr = 0.0, rebelStr = 0.0;
        int othersAlive = 0;
        for (const auto& p : obs.players) {
            if (!p.alive || p.id == obs.viewerId) continue;
            othersAlive++;
            const double pw = p.hp * 2.0 + p.handCount * 0.5;
            if (p.isLord || p.revealedLoyal) loyalStr += pw;
            else if (p.revealedRebel) rebelStr += pw;
        }
        if (othersAlive <= 1) return 1.6;
        if (rebelStr > loyalStr) return (tp->isLord ? -1.5 : (b.pRebel * 1.3 - b.pLoyal * 0.6));
        return tp->isLord ? 0.6 : (b.pLoyal * 1.2 - b.pRebel * 0.4);
    };

    const PlayerPublicView* self = nullptr;
    for (const auto& p : obs.players) if (p.id == obs.viewerId) { self = &p; break; }
    if (!self) return -10.0;

    if (cmd.type == CommandType::UseSkill) {
        if (cmd.skill == SkillChoice::DaoyuanLeave && cmd.target.has_value()) {
            const double allySign = -targetHostility(*cmd.target);
            return allySign > 0 ? 22.0 : -20.0;
        }
        if (cmd.skill == SkillChoice::JiaxinDraw && cmd.target.has_value()) {
            return (-targetHostility(*cmd.target) > 0) ? 14.0 : -12.0;
        }
        if (cmd.skill == SkillChoice::JiaxinDiscard && cmd.target.has_value()) {
            return targetHostility(*cmd.target) * 14.0;
        }
        if (cmd.skill == SkillChoice::ZaobaAlarm) return 12.0;
        return -5.0;
    }

    const char nativeType = cardType(cmd.cardId);
    const char effType = (cmd.asType != 0) ? cmd.asType : nativeType;

    switch (effType) {
        case 'P':
            return (self->hp <= 1) ? 45.0 : (self->hp < self->maxHp ? 24.0 : -10.0);
        case 'C':
            return 28.0; // 无中生有稳赚手牌差
        case 'E': {
            const EquipKind ek = cardEquipKind(cmd.cardId);
            if (ek == EquipKind::Weapon && self->weapon == kNoCard) return 22.0 + cardDef(cmd.cardId).range;
            if (ek == EquipKind::Armor && self->armor == kNoCard) return 24.0;
            if (ek == EquipKind::MountP1 && self->mountP1 == kNoCard) return 18.0;
            if (ek == EquipKind::MountM1 && self->mountM1 == kNoCard) return 16.0;
            if (std::strcmp(cardName(cmd.cardId), "白银狮子") == 0 && self->hp < self->maxHp) return 25.0;
            if (ek == EquipKind::Weapon && std::strcmp(cardName(cmd.cardId), "诸葛连弩") == 0) return 20.0;
            return -2.0; // 不随意顶掉已有好装备
        }
        case 'Z': {
            // 只有在手牌里有可用【杀】且还能出杀时才喝酒
            bool hasKill = false;
            for (CardId c : obs.viewerHand) {
                if (c != cmd.cardId && cardType(c) == 'K') { hasKill = true; break; }
            }
            return (hasKill && self->killUsed == 0 && !self->cannotKill) ? 19.0 : -4.0;
        }
        case 'K': {
            if (!cmd.target.has_value()) return -10.0;
            const double host = targetHostility(*cmd.target);
            if (host <= 0.0) return -30.0;
            bool undodgeable = false;
            if (effType != nativeType) (void)canUseAsType(self->character, cmd.cardId, 'K', undodgeable);
            else if (isYuqiu(self->character) && cardSuit(cmd.cardId) == SUIT_DIAMOND) undodgeable = true;
            const double pHit = 1.0 - estimateKillEvadeProb(obs, pool, obs.viewerId, *cmd.target, cmd.cardId, undodgeable);
            const PlayerPublicView* tp = nullptr;
            for (const auto& p : obs.players) if (p.id == *cmd.target) { tp = &p; break; }
            double finishBonus = (tp && tp->hp <= (self->wineBuff ? 2 : 1)) ? 16.0 : 0.0;
            if (tp && isCuipi(tp->character)) finishBonus += 8.0;
            const double peachPenalty = (nativeType == 'P' && self->hp <= 2) ? -12.0 : 0.0;
            return host * (12.0 + pHit * (18.0 + finishBonus)) + peachPenalty;
        }
        case 'F': {
            if (!cmd.target.has_value()) return -10.0;
            const double host = targetHostility(*cmd.target);
            if (host <= 0.0) return -30.0;
            int myKills = 0;
            for (CardId c : obs.viewerHand) if (c != cmd.cardId && cardType(c) == 'K') myKills++;
            const double pLose = estimateDuelLoseProb(obs, pool, *cmd.target, myKills);
            return host * (18.0 * (1.0 - pLose)) - 22.0 * pLose;
        }
        case 'N':
        case 'W': {
            double net = 0.0;
            for (const auto& p : obs.players) {
                if (!p.alive || p.id == obs.viewerId) continue;
                if (obs.mode == MatchMode::TeamBattle && p.team == obs.viewerTeam) continue;
                const double pDmg = 1.0 - hypergeomAtLeastOne(
                    p.handCount, (effType == 'N') ? pool.kills : pool.dodges, pool.totalUnknown);
                net += targetHostility(p.id) * pDmg * 14.0;
            }
            return net;
        }
        case 'S':
            return cmd.target.has_value() ? targetHostility(*cmd.target) * 24.0 : -10.0;
        case 'G':
            return cmd.target.has_value() ? targetHostility(*cmd.target) * 19.0 : -10.0;
        case 'L':
        case 'U':
            return cmd.target.has_value() ? targetHostility(*cmd.target) * 21.0 : -10.0;
        case 'R':
            return cmd.target.has_value() ? targetHostility(*cmd.target) * 15.0 : -10.0;
        case 'B':
            return cmd.target.has_value() ? targetHostility(*cmd.target) * 17.0 : -10.0;
        case 'V':
            return (cmd.target.has_value() && cmd.secondaryTarget.has_value())
                       ? (targetHostility(*cmd.target) + targetHostility(*cmd.secondaryTarget)) * 7.0
                       : -5.0;
        case 'Y': {
            double net = 0.0;
            for (const auto& p : obs.players) {
                if (!p.alive || p.hp >= p.maxHp) continue;
                const double friendWeight = (p.id == obs.viewerId) ? 1.5 : -targetHostility(p.id);
                net += friendWeight * 12.0;
            }
            return net;
        }
        case 'H': {
            double net = 0.0;
            for (const auto& p : obs.players) {
                if (!p.alive) continue;
                const double fw = (p.id == obs.viewerId) ? 1.2 : -targetHostility(p.id);
                net += fw * 5.0;
            }
            return net;
        }
        case 'T':
            return -1.0; // 闪电风险高，默认不主动挂己身
        default:
            return 0.0;
    }
}

PolicyDecision HeuristicPolicy::decidePlay(const PlayerObservation& obs,
                                           const std::vector<GameCommand>& legalCmds,
                                           std::mt19937_64& aiRng) {
    PolicyDecision dec{};
    dec.command = legalCmds.back(); // EndPlayPhase
    const UnknownPoolCounts pool = buildUnknownPool(obs);

    double bestScore = 0.5; // 必须优于 EndPlayPhase(0.0) 才出牌
    for (const auto& cmd : legalCmds) {
        dec.nodesVisited++;
        double sc = scoreCommandHeuristic(obs, pool, cmd, beliefs_);
        // 微小确定性扰动打破平分
        sc += static_cast<double>(randBounded(aiRng, 100)) * 1e-4;
        if (sc > bestScore) {
            bestScore = sc;
            dec.command = cmd;
        }
    }
    return dec;
}

PolicyDecision HeuristicPolicy::decideResponse(const PlayerObservation& obs,
                                               const ResponseContext& ctx,
                                               const std::vector<GameCommand>& legalResponses,
                                               std::mt19937_64& /*aiRng*/) {
    PolicyDecision dec{};
    dec.nodesVisited = 1;
    dec.command = legalResponses.back(); // Decline
    if (legalResponses.size() <= 1) return dec;

    if (ctx.kind == ResponseKind::Wuxie) {
        if (shouldUseWuxieGeneric(obs, ctx, beliefs_)) {
            dec.command = legalResponses.front();
        }
        return dec;
    }
    // 闪、杀（决斗/南蛮）、濒死桃、困困惊醒：默认交出第一张合法响应牌
    dec.command = legalResponses.front();
    return dec;
}

// ==================== 3. TeamAlphaBetaPolicy (5v5 零和概率响应搜索) ====================
TeamAlphaBetaPolicy::TeamAlphaBetaPolicy(SearchBudget budget) : budget_(budget) {}

PolicyMetadata TeamAlphaBetaPolicy::metadata() const {
    return { "TeamAlphaBeta-ProbResp", 2, budget_ };
}

double TeamAlphaBetaPolicy::enemyReplyMinValue(const PlayerObservation& obs,
                                               const UnknownPoolCounts& pool,
                                               const SimState& stateAfterOurMove,
                                               double alpha,
                                               double beta,
                                               int& nodesVisited,
                                               bool& hitFuse,
                                               int64_t deadlineUs) const {
    const double baseEval = HeuristicPolicy::evaluateTeamState(stateAfterOurMove, obs.viewerTeam);
    if (stateAfterOurMove.checkTerminal().termination != MatchTermination::Ongoing) {
        return baseEval;
    }
    if (nodesVisited >= budget_.maxNodes) return baseEval;
    if (deadlineUs > 0 && steadyNowUs() >= deadlineUs) { hitFuse = true; return baseEval; }

    // 选择 1 名最具威胁的存活敌方代表，用概率响应模型评估其最伤我方的反击（绝不窥视其真实手牌）
    const SimPlayer* bestEnemy = nullptr;
    double bestThreat = -1.0;
    for (const auto& p : stateAfterOurMove.players) {
        if (!p.alive || p.team == obs.viewerTeam || p.unknownHandCount <= 0) continue;
        const double threat = p.unknownHandCount * 2.0 + stateAfterOurMove.attackRange(p.id) * 1.5 +
                              (p.weapon != kNoCard ? 2.0 : 0.0);
        if (threat > bestThreat) { bestThreat = threat; bestEnemy = &p; }
    }
    if (!bestEnemy) return baseEval;

    // 概率估算该敌方手里持有【杀】的概率
    const double pEnemyHasKill = hypergeomAtLeastOne(bestEnemy->unknownHandCount, pool.kills, pool.totalUnknown);
    if (pEnemyHasKill < 0.05) return baseEval;

    double minEval = baseEval;
    for (const auto& ally : stateAfterOurMove.players) {
        if (!ally.alive || ally.team != obs.viewerTeam) continue;
        if (stateAfterOurMove.distance(bestEnemy->id, ally.id) > stateAfterOurMove.attackRange(bestEnemy->id)) {
            continue;
        }
        if (isKunkun(ally.character) && ally.flipped) continue;

        nodesVisited++;
        // 我方该角色被杀命中的概率
        double pAllyDodge = 0.0;
        if (ally.id == obs.viewerId) {
            for (CardId c : stateAfterOurMove.viewerHand) {
                if (cardType(c) == 'D') { pAllyDodge = 1.0; break; }
            }
        } else {
            pAllyDodge = hypergeomAtLeastOne(ally.unknownHandCount, pool.dodges, pool.totalUnknown);
        }

        SimState hitSim = stateAfterOurMove;
        if (SimPlayer* victim = hitSim.findPlayer(ally.id)) {
            const int dmg = isCuipi(victim->character) ? 2 : 1;
            victim->hp -= dmg;
            if (victim->hp <= 0) { victim->alive = false; victim->hp = 0; }
        }
        const double hitEval = HeuristicPolicy::evaluateTeamState(hitSim, obs.viewerTeam);
        const double pEffectiveHit = pEnemyHasKill * (1.0 - pAllyDodge);
        const double expVal = pEffectiveHit * hitEval + (1.0 - pEffectiveHit) * baseEval;

        minEval = (std::min)(minEval, expVal);
        beta = (std::min)(beta, minEval);
        if (beta <= alpha || nodesVisited >= budget_.maxNodes) break;
        if (deadlineUs > 0 && steadyNowUs() >= deadlineUs) { hitFuse = true; break; }
    }
    return minEval;
}

double TeamAlphaBetaPolicy::expectedMoveValue(const PlayerObservation& obs,
                                              const UnknownPoolCounts& pool,
                                              const SimState& baseSim,
                                              const GameCommand& cmd,
                                              int depthLeft,
                                              double alpha,
                                              double beta,
                                              int& nodesVisited,
                                              bool& hitFuse,
                                              int64_t deadlineUs) const {
    nodesVisited++;
    auto evalLeaf = [&](const SimState& st) -> double {
        if (depthLeft <= 1 || nodesVisited >= budget_.maxNodes) {
            return HeuristicPolicy::evaluateTeamState(st, obs.viewerTeam);
        }
        return enemyReplyMinValue(obs, pool, st, alpha, beta, nodesVisited, hitFuse, deadlineUs);
    };

    if (cmd.type == CommandType::EndPlayPhase) {
        return evalLeaf(baseSim);
    }

    if (cmd.type == CommandType::UseSkill) {
        SimState next = baseSim;
        next.applyDeterministic(cmd, true, false);
        return evalLeaf(next);
    }

    const char nativeType = cardType(cmd.cardId);
    const char effType = (cmd.asType != 0) ? cmd.asType : nativeType;

    // 杀：按超几何概率响应模型混合 闪避 vs 命中
    if (effType == 'K' && cmd.target.has_value()) {
        const SimPlayer* ap = baseSim.findPlayer(cmd.actor);
        bool undodgeable = false;
        if (ap) {
            if (effType != nativeType) (void)canUseAsType(ap->character, cmd.cardId, 'K', undodgeable);
            else if (isYuqiu(ap->character) && cardSuit(cmd.cardId) == SUIT_DIAMOND) undodgeable = true;
        }
        const double pEvade = estimateKillEvadeProb(obs, pool, cmd.actor, *cmd.target, cmd.cardId, undodgeable);
        SimState hitState = baseSim;
        hitState.applyDeterministic(cmd, true, false);
        SimState missState = baseSim;
        missState.applyDeterministic(cmd, false, false);

        // 若命中致濒死，再用目标自持桃概率折衷
        const SimPlayer* afterTgt = hitState.findPlayer(*cmd.target);
        double vHit = evalLeaf(hitState);
        if (afterTgt && !afterTgt->alive) {
            const double pSave = estimateSelfPeachProb(obs, pool, *cmd.target);
            if (pSave > 0.01) {
                SimState savedState = hitState;
                if (SimPlayer* sp = savedState.findPlayer(*cmd.target)) {
                    sp->alive = true;
                    sp->hp = 1;
                    if (sp->unknownHandCount > 0) sp->unknownHandCount--;
                }
                vHit = pSave * evalLeaf(savedState) + (1.0 - pSave) * vHit;
            }
        }
        const double vMiss = evalLeaf(missState);
        return pEvade * vMiss + (1.0 - pEvade) * vHit;
    }

    // 决斗：混合胜负概率 + 敌方无懈概率（被无懈时对手亦消耗 1 张无懈手牌）
    auto applyNegatedWithEnemyWuxieCost = [&](const SimState& src) {
        SimState negSt = src;
        negSt.applyDeterministic(cmd, false, true);
        for (auto& ep : negSt.players) {
            if (ep.alive && ep.team != obs.viewerTeam && ep.unknownHandCount > 0) {
                ep.unknownHandCount--;
                break;
            }
        }
        return negSt;
    };

    if (effType == 'F' && cmd.target.has_value()) {
        int myKills = 0;
        for (CardId c : obs.viewerHand) if (c != cmd.cardId && cardType(c) == 'K') myKills++;
        const double pLose = estimateDuelLoseProb(obs, pool, *cmd.target, myKills);
        const double pWuxie = estimateEnemyWuxieProb(
            obs, pool, [&](const PlayerPublicView& pv) { return pv.team != obs.viewerTeam; });
        SimState winSt = baseSim;  winSt.applyDeterministic(cmd, true, false);
        SimState loseSt = baseSim; loseSt.applyDeterministic(cmd, false, false);
        SimState negSt = applyNegatedWithEnemyWuxieCost(baseSim);
        const double vResolved = (1.0 - pLose) * evalLeaf(winSt) + pLose * evalLeaf(loseSt);
        return pWuxie * evalLeaf(negSt) + (1.0 - pWuxie) * vResolved;
    }

    // AOE（南蛮/万箭）：对所有敌方按各自超几何受伤概率汇总期望伤害
    if (effType == 'N' || effType == 'W') {
        SimState expState = baseSim;
        auto it = std::find(expState.viewerHand.begin(), expState.viewerHand.end(), cmd.cardId);
        if (it != expState.viewerHand.end()) expState.viewerHand.erase(it);
        if (SimPlayer* self = expState.findPlayer(cmd.actor)) {
            if (self->unknownHandCount > 0) self->unknownHandCount--;
        }
        double bonus = 0.0;
        for (auto& p : expState.players) {
            if (!p.alive || p.team == obs.viewerTeam) continue;
            const double pAvoid = hypergeomAtLeastOne(
                p.unknownHandCount, (effType == 'N') ? pool.kills : pool.dodges, pool.totalUnknown);
            const double pDmg = 1.0 - pAvoid;
            bonus += pDmg * (isCuipi(p.character) ? 24.0 : 14.0) + pAvoid * 3.5; // 消耗敌方杀/闪也有收益
        }
        return evalLeaf(expState) + bonus;
    }

    // 其余锦囊/桃/酒/装备
    SimState resolved = baseSim;
    resolved.applyDeterministic(cmd, true, false);
    if (effType == 'G' || effType == 'S' || effType == 'L' || effType == 'U' || effType == 'R') {
        const double pWuxie = estimateEnemyWuxieProb(
            obs, pool, [&](const PlayerPublicView& pv) { return pv.team != obs.viewerTeam; });
        SimState negSt = applyNegatedWithEnemyWuxieCost(baseSim);
        return pWuxie * evalLeaf(negSt) + (1.0 - pWuxie) * evalLeaf(resolved);
    }

    return evalLeaf(resolved);
}

PolicyDecision TeamAlphaBetaPolicy::decidePlay(const PlayerObservation& obs,
                                               const std::vector<GameCommand>& legalCmds,
                                               std::mt19937_64& aiRng) {
    PolicyDecision dec{};
    dec.command = legalCmds.back(); // EndPlayPhase 保底
    if (legalCmds.size() <= 1) return dec;

    const UnknownPoolCounts pool = buildUnknownPool(obs);
    std::array<IdentityBelief, kMaxPlayers + 1> dummyBeliefs{};

    // 先按启发式排序取 Top-K 候选（避免重复手牌组合浪费预算，且超时立即具备优质启发式回退）
    struct ScoredCmd { GameCommand cmd; double heur; };
    std::vector<ScoredCmd> ordered;
    ordered.reserve(legalCmds.size());
    for (const auto& cmd : legalCmds) {
        ordered.push_back({ cmd, HeuristicPolicy::scoreCommandHeuristic(obs, pool, cmd, dummyBeliefs) });
    }
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const ScoredCmd& a, const ScoredCmd& b) { return a.heur > b.heur; });

    // 先默认锁定最优启发式合法动作作为紧急回退
    if (ordered.front().heur > 0.5) {
        dec.command = ordered.front().cmd;
    }

    const int64_t deadlineUs = (!budget_.deterministicMode && budget_.maxMs > 0)
                                   ? (steadyNowUs() + static_cast<int64_t>(budget_.maxMs) * 1000LL)
                                   : 0;
    const SimState baseSim = SimState::fromObservation(obs);
    const size_t maxBranch = (std::min)(ordered.size(), static_cast<size_t>(10));

    // 确保 EndPlayPhase 参与比较，避免负收益强行出牌
    bool endIncluded = false;
    for (size_t i = 0; i < maxBranch; ++i) {
        if (ordered[i].cmd.type == CommandType::EndPlayPhase) { endIncluded = true; break; }
    }

    double alpha = -1e9;
    const double beta = 1e9;
    double bestScore = -1e9;
    GameCommand bestCmd = legalCmds.back();

    auto evaluateCandidate = [&](const ScoredCmd& sc) {
        if (dec.nodesVisited >= budget_.maxNodes) return;
        if (deadlineUs > 0 && steadyNowUs() >= deadlineUs) { dec.hitTimeFuse = true; return; }
        double val = expectedMoveValue(obs, pool, baseSim, sc.cmd, budget_.maxDepth,
                                       alpha, beta, dec.nodesVisited, dec.hitTimeFuse, deadlineUs);
        // 加入极小启发式先验和确定性破平扰动
        val += sc.heur * 0.08 + static_cast<double>(randBounded(aiRng, 100)) * 1e-4;
        if (val > bestScore) {
            bestScore = val;
            bestCmd = sc.cmd;
            alpha = (std::max)(alpha, bestScore);
        }
    };

    for (size_t i = 0; i < maxBranch; ++i) {
        evaluateCandidate(ordered[i]);
        if (dec.hitTimeFuse || dec.nodesVisited >= budget_.maxNodes) break;
    }
    if (!endIncluded && !dec.hitTimeFuse && dec.nodesVisited < budget_.maxNodes) {
        evaluateCandidate({ legalCmds.back(), 0.0 });
    }

    if (dec.nodesVisited > 0 && bestScore > -1e8) {
        dec.command = bestCmd;
    }
    return dec;
}

PolicyDecision TeamAlphaBetaPolicy::decideResponse(const PlayerObservation& obs,
                                                   const ResponseContext& ctx,
                                                   const std::vector<GameCommand>& legalResponses,
                                                   std::mt19937_64& /*aiRng*/) {
    PolicyDecision dec{};
    dec.nodesVisited = 1;
    dec.command = legalResponses.back(); // Decline
    if (legalResponses.size() <= 1) return dec;

    if (ctx.kind == ResponseKind::Wuxie) {
        std::array<IdentityBelief, kMaxPlayers + 1> unused{};
        if (shouldUseWuxieGeneric(obs, ctx, unused)) {
            dec.command = legalResponses.front();
        }
        return dec;
    }
    dec.command = legalResponses.front();
    return dec;
}

// ==================== 4. ClassicBeliefPolicy (经典多方非零和公开信念展望) ====================
ClassicBeliefPolicy::ClassicBeliefPolicy(SearchBudget budget) : budget_(budget) {}

PolicyMetadata ClassicBeliefPolicy::metadata() const {
    return { "ClassicBelief-Lookahead", 2, budget_ };
}

void ClassicBeliefPolicy::resetMatch(MatchMode /*mode*/, int playerCount) {
    initBeliefs(beliefs_, playerCount);
}

void ClassicBeliefPolicy::onPublicEvent(const GameEvent& ev) {
    updateBeliefFromPublicEvent(beliefs_, ev);
}

double ClassicBeliefPolicy::evaluateClassicUtility(const SimState& sim, const PlayerObservation& obs) const {
    const SimPlayer* self = sim.findPlayer(obs.viewerId);
    if (!self || !self->alive) return -1000.0;

    double selfPower = self->hp * 15.0 + equipValue(*self) + characterSkillModifier(*self);
    for (CardId c : sim.viewerHand) selfPower += cardHandWeight(c);

    double loyalPower = 0.0;
    double rebelPower = 0.0;
    double lordHp = 0.0;
    int othersAlive = 0;

    for (const auto& p : sim.players) {
        if (!p.alive) continue;
        const double pw = 24.0 + p.hp * 11.0 + p.unknownHandCount * 3.2 + equipValue(p);
        if (p.isLord) {
            lordHp = p.hp;
            loyalPower += pw * 1.4;
        } else if (p.id != obs.viewerId) {
            othersAlive++;
            const auto& b = beliefs_[p.id];
            loyalPower += pw * b.pLoyal;
            rebelPower += pw * b.pRebel;
        }
    }

    switch (obs.viewerIdentity) {
        case ID_MP:
            return selfPower * 1.3 + loyalPower - rebelPower * 1.15;
        case ID_ZP:
            if (lordHp <= 0) return -900.0;
            return selfPower + lordHp * 18.0 + loyalPower - rebelPower * 1.15;
        case ID_FP:
            if (lordHp <= 0) return 900.0;
            return selfPower + rebelPower - lordHp * 22.0 - loyalPower * 0.9;
        case ID_NJ: {
            if (othersAlive == 0) return 1500.0;
            if (othersAlive == 1) return selfPower * 1.5 - (loyalPower + rebelPower);
            // 局势平衡：保主公不早死，同时惩罚双方实力失衡
            const double lordPenalty = (lordHp <= 0) ? -800.0 : (lordHp <= 1 ? -60.0 : 0.0);
            const double imbalance = std::abs(loyalPower - rebelPower);
            return selfPower * 1.4 + lordPenalty - imbalance * 0.45 - (loyalPower + rebelPower) * 0.15;
        }
    }
    return selfPower;
}

PolicyDecision ClassicBeliefPolicy::decidePlay(const PlayerObservation& obs,
                                               const std::vector<GameCommand>& legalCmds,
                                               std::mt19937_64& aiRng) {
    PolicyDecision dec{};
    dec.command = legalCmds.back();
    if (legalCmds.size() <= 1) return dec;

    const UnknownPoolCounts pool = buildUnknownPool(obs);
    const SimState baseSim = SimState::fromObservation(obs);
    const int64_t deadlineUs = (!budget_.deterministicMode && budget_.maxMs > 0)
                                   ? (steadyNowUs() + static_cast<int64_t>(budget_.maxMs) * 1000LL)
                                   : 0;

    // 启发式预排并保留最优启发式作回退
    struct Scored { GameCommand cmd; double h; };
    std::vector<Scored> list;
    list.reserve(legalCmds.size());
    for (const auto& c : legalCmds) {
        list.push_back({ c, HeuristicPolicy::scoreCommandHeuristic(obs, pool, c, beliefs_) });
    }
    std::stable_sort(list.begin(), list.end(), [](const Scored& a, const Scored& b) { return a.h > b.h; });
    if (list.front().h > 0.5) dec.command = list.front().cmd;

    double bestUtil = evaluateClassicUtility(baseSim, obs);
    GameCommand bestCmd = legalCmds.back();

    const size_t cap = (std::min)(list.size(), static_cast<size_t>(12));
    for (size_t i = 0; i < cap; ++i) {
        if (dec.nodesVisited >= budget_.maxNodes) break;
        if (deadlineUs > 0 && steadyNowUs() >= deadlineUs) { dec.hitTimeFuse = true; break; }
        dec.nodesVisited++;

        const auto& cmd = list[i].cmd;
        if (cmd.type == CommandType::EndPlayPhase) continue;

        double util = bestUtil - 1.0;
        const char effType = (cmd.type == CommandType::PlayCard)
                                 ? ((cmd.asType != 0) ? cmd.asType : cardType(cmd.cardId))
                                 : 0;

        if (effType == 'K' && cmd.target.has_value()) {
            const SimPlayer* ap = baseSim.findPlayer(cmd.actor);
            bool undodge = false;
            if (ap && cmd.asType != 0) (void)canUseAsType(ap->character, cmd.cardId, 'K', undodge);
            else if (ap && isYuqiu(ap->character) && cardSuit(cmd.cardId) == SUIT_DIAMOND) undodge = true;
            const double pEvade = estimateKillEvadeProb(obs, pool, cmd.actor, *cmd.target, cmd.cardId, undodge);
            SimState hitSt = baseSim; hitSt.applyDeterministic(cmd, true, false);
            SimState missSt = baseSim; missSt.applyDeterministic(cmd, false, false);
            util = pEvade * evaluateClassicUtility(missSt, obs) +
                   (1.0 - pEvade) * evaluateClassicUtility(hitSt, obs);
        } else {
            SimState next = baseSim;
            next.applyDeterministic(cmd, true, false);
            util = evaluateClassicUtility(next, obs);
        }

        util += list[i].h * 0.25 + static_cast<double>(randBounded(aiRng, 100)) * 1e-4;
        if (util > bestUtil) {
            bestUtil = util;
            bestCmd = cmd;
        }
    }

    dec.command = bestCmd;
    return dec;
}

PolicyDecision ClassicBeliefPolicy::decideResponse(const PlayerObservation& obs,
                                                   const ResponseContext& ctx,
                                                   const std::vector<GameCommand>& legalResponses,
                                                   std::mt19937_64& /*aiRng*/) {
    PolicyDecision dec{};
    dec.nodesVisited = 1;
    dec.command = legalResponses.back();
    if (legalResponses.size() <= 1) return dec;

    if (ctx.kind == ResponseKind::Wuxie) {
        if (shouldUseWuxieGeneric(obs, ctx, beliefs_)) {
            dec.command = legalResponses.front();
        }
        return dec;
    }
    dec.command = legalResponses.front();
    return dec;
}

// ==================== 5. SmartPolicy (模式自动分派) ====================
SmartPolicy::SmartPolicy(SearchBudget teamBudget, SearchBudget classicBudget)
    : teamPolicy_(teamBudget), classicPolicy_(classicBudget) {}

PolicyMetadata SmartPolicy::metadata() const {
    return (activeMode_ == MatchMode::TeamBattle) ? teamPolicy_.metadata() : classicPolicy_.metadata();
}

void SmartPolicy::resetMatch(MatchMode mode, int playerCount) {
    activeMode_ = mode;
    teamPolicy_.resetMatch(mode, playerCount);
    classicPolicy_.resetMatch(mode, playerCount);
}

void SmartPolicy::onPublicEvent(const GameEvent& ev) {
    classicPolicy_.onPublicEvent(ev);
}

PolicyDecision SmartPolicy::decidePlay(const PlayerObservation& obs,
                                       const std::vector<GameCommand>& legalCmds,
                                       std::mt19937_64& aiRng) {
    if (obs.mode == MatchMode::TeamBattle) {
        return teamPolicy_.decidePlay(obs, legalCmds, aiRng);
    }
    return classicPolicy_.decidePlay(obs, legalCmds, aiRng);
}

PolicyDecision SmartPolicy::decideResponse(const PlayerObservation& obs,
                                           const ResponseContext& ctx,
                                           const std::vector<GameCommand>& legalResponses,
                                           std::mt19937_64& aiRng) {
    if (obs.mode == MatchMode::TeamBattle) {
        return teamPolicy_.decideResponse(obs, ctx, legalResponses, aiRng);
    }
    return classicPolicy_.decideResponse(obs, ctx, legalResponses, aiRng);
}

} // namespace pig
