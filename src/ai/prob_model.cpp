#include "ai/prob_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace pig {

UnknownPoolCounts buildUnknownPool(const PlayerObservation& obs) {
    std::array<bool, DECK_SIZE> visible{};

    auto mark = [&](CardId c) {
        if (isValidCardId(c)) visible[c] = true;
    };

    for (CardId c : obs.viewerHand) mark(c);
    for (CardId c : obs.publicDiscardPile) mark(c);
    for (const auto& p : obs.players) {
        mark(p.weapon);
        mark(p.armor);
        mark(p.mountP1);
        mark(p.mountM1);
        mark(p.delayed);
    }

    UnknownPoolCounts counts{};
    for (int i = 0; i < DECK_SIZE; ++i) {
        if (visible[i]) continue;
        const CardId id = static_cast<CardId>(i);
        counts.totalUnknown++;
        const char ct = cardType(id);
        if (ct == 'D') counts.dodges++;
        else if (ct == 'K') counts.kills++;
        else if (ct == 'P') counts.peaches++;
        else if (ct == 'J') counts.wuxies++;

        const Suit s = cardSuit(id);
        if (isRedSuit(s)) counts.redCards++;
        if (s == SUIT_SPADE) counts.spades++;
        if (s == SUIT_DIAMOND) counts.diamonds++;
    }
    return counts;
}

double hypergeomAtLeastOne(int drawCount, int successCount, int populationSize) {
    if (drawCount <= 0 || successCount <= 0 || populationSize <= 0) return 0.0;
    if (successCount >= populationSize) return 1.0;
    if (drawCount > populationSize - successCount) return 1.0;

    double pZero = 1.0;
    for (int k = 0; k < drawCount; ++k) {
        const double num = static_cast<double>(populationSize - successCount - k);
        const double den = static_cast<double>(populationSize - k);
        if (den <= 0.0) break;
        pZero *= (num / den);
    }
    return std::clamp(1.0 - pZero, 0.0, 1.0);
}

static const PlayerPublicView* findPub(const PlayerObservation& obs, PlayerId pid) {
    for (const auto& p : obs.players) {
        if (p.id == pid) return &p;
    }
    return nullptr;
}

double estimateKillEvadeProb(const PlayerObservation& obs,
                             const UnknownPoolCounts& pool,
                             PlayerId attacker,
                             PlayerId target,
                             CardId killCard,
                             bool undodgeable) {
    const PlayerPublicView* ap = findPub(obs, attacker);
    const PlayerPublicView* tp = findPub(obs, target);
    if (!ap || !tp || !tp->alive) return 1.0;

    const bool ignoreArmor = (ap->weapon != kNoCard && std::strcmp(cardName(ap->weapon), "青釭剑") == 0);
    const bool isFire = cardIsFire(killCard);
    const bool isThunder = cardIsThunder(killCard);
    const bool skipDodge = undodgeable ||
                           (ap->weapon != kNoCard && std::strcmp(cardName(ap->weapon), "朱雀羽扇") == 0 && isFire);

    double armorBlock = 0.0;
    if (!ignoreArmor && tp->armor != kNoCard) {
        const char* an = cardName(tp->armor);
        if (std::strcmp(an, "藤甲") == 0 && !isFire && !isThunder) {
            return 1.0;
        }
        if (std::strcmp(an, "仁王盾") == 0 && cardIsBlack(killCard)) {
            return 1.0;
        }
        if (std::strcmp(an, "八卦阵") == 0 && !skipDodge && pool.totalUnknown > 0) {
            armorBlock = static_cast<double>(pool.redCards) / static_cast<double>(pool.totalUnknown);
        }
    }

    if (skipDodge) {
        return std::clamp(armorBlock, 0.0, 1.0);
    }

    const double handDodge = hypergeomAtLeastOne(tp->handCount, pool.dodges, pool.totalUnknown);
    return std::clamp(armorBlock + (1.0 - armorBlock) * handDodge, 0.0, 1.0);
}

double estimateDuelLoseProb(const PlayerObservation& obs,
                            const UnknownPoolCounts& pool,
                            PlayerId target,
                            int attackerRemainingKills) {
    const PlayerPublicView* tp = findPub(obs, target);
    if (!tp || !tp->alive || tp->handCount <= 0 || pool.totalUnknown <= 0) return 0.0;

    int effKills = pool.kills;
    if (isYuqiu(tp->character)) effKills = (std::min)(pool.totalUnknown, effKills + pool.diamonds / 2);
    if (isEe(tp->character))    effKills = (std::min)(pool.totalUnknown, effKills + pool.peaches);

    const int h = tp->handCount;
    const int need = attackerRemainingKills + 1;
    if (need > h || need > effKills) return 0.0;

    // 精确递推超几何 PMF P(X = k) 并累加 k >= need
    const int N = pool.totalUnknown;
    const int M = effKills;
    if (h > N) return 0.0;

    auto logChoose = [](int n, int k) -> double {
        if (k < 0 || k > n) return -1e300;
        return std::lgamma(n + 1.0) - std::lgamma(k + 1.0) - std::lgamma(n - k + 1.0);
    };

    const double logDen = logChoose(N, h);
    double prob = 0.0;
    const int maxK = (std::min)(h, M);
    for (int k = need; k <= maxK; ++k) {
        if (h - k > N - M) continue;
        const double lp = logChoose(M, k) + logChoose(N - M, h - k) - logDen;
        prob += std::exp(lp);
    }
    return std::clamp(prob, 0.0, 1.0);
}

double estimateSelfPeachProb(const PlayerObservation& obs,
                             const UnknownPoolCounts& pool,
                             PlayerId target) {
    const PlayerPublicView* tp = findPub(obs, target);
    if (!tp || !tp->alive || tp->handCount <= 0) return 0.0;
    int effPeaches = pool.peaches;
    if (isTianyu(tp->character)) {
        effPeaches = (std::min)(pool.totalUnknown, effPeaches + pool.spades);
    }
    return hypergeomAtLeastOne(tp->handCount, effPeaches, pool.totalUnknown);
}

double estimateEnemyWuxieProb(const PlayerObservation& obs,
                              const UnknownPoolCounts& pool,
                              const std::function<bool(const PlayerPublicView&)>& isEnemy) {
    int oppCards = 0;
    for (const auto& p : obs.players) {
        if (p.alive && isEnemy(p)) {
            oppCards += p.handCount;
        }
    }
    return hypergeomAtLeastOne(oppCards, pool.wuxies, pool.totalUnknown);
}

} // namespace pig
