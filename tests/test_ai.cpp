#include "tests/test_harness.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

#include "ai/ai_engine.h"
#include "ai/prob_model.h"
#include "core/game_engine.h"
#include "core/logger.h"

using namespace pig;

namespace {

void testHypergeometricProbabilities() {
    PIG_CHECK(std::abs(hypergeomAtLeastOne(0, 5, 10) - 0.0) < 1e-12, "h=0 => 0");
    PIG_CHECK(std::abs(hypergeomAtLeastOne(3, 0, 10) - 0.0) < 1e-12, "M=0 => 0");
    PIG_CHECK(std::abs(hypergeomAtLeastOne(3, 5, 0) - 0.0) < 1e-12, "N=0 => 0");
    PIG_CHECK(std::abs(hypergeomAtLeastOne(9, 2, 10) - 1.0) < 1e-12, "h > N-M => 1");
    // 1 - C(8,2)/C(10,2) = 1 - 28/45 = 17/45
    const double exact = 17.0 / 45.0;
    PIG_CHECK(std::abs(hypergeomAtLeastOne(2, 2, 10) - exact) < 1e-12, "hypergeom(2,2,10) == 17/45");
    // 1 - C(10,3)/C(12,3) = 1 - 120/220 = 100/220 = 5/11
    PIG_CHECK(std::abs(hypergeomAtLeastOne(3, 2, 12) - (5.0 / 11.0)) < 1e-12, "hypergeom(3,2,12) == 5/11");
}

void testHiddenInfoVisibilityIsolation() {
    // 构造经典模式与 5v5 团战，篡改他家隐藏手牌内容（保持张数不变）和抽牌堆顺序，验证 Observation 与 AI 决策 100% 不变
    for (MatchMode mode : { MatchMode::TeamBattle, MatchMode::Classic }) {
        MatchConfig cfg{};
        cfg.mode = mode;
        cfg.playerCount = (mode == MatchMode::TeamBattle) ? 10 : 7;
        cfg.masterSeed = (mode == MatchMode::TeamBattle) ? 7771ULL : 7772ULL;
        cfg.silentLog = true;

        GameEngine e1, e2;
        e1.initMatch(cfg);
        e2.initMatch(cfg);

        // 推到 Play 阶段
        while (!e1.isGameOver() && e1.state().phase != TurnPhase::Play) e1.step();
        while (!e2.isGameOver() && e2.state().phase != TurnPhase::Play) e2.step();
        PIG_CHECK(!e1.isGameOver() && e1.state().phase == TurnPhase::Play, "reached Play phase for visibility test");

        const PlayerId actor = e1.state().currentPlayer;
        auto& st2 = e2.mutableStateForTest();

        // 收集所有非 actor 的手牌 + 抽牌堆，重新洗牌后按原张数发回给非 actor 与抽牌堆（保持非 actor 手牌数和总集合严格不变）
        std::vector<CardId> hiddenPool;
        std::vector<size_t> origCounts(static_cast<size_t>(st2.playerCount) + 1, 0);
        for (int i = 1; i <= st2.playerCount; ++i) {
            const PlayerId pid = static_cast<PlayerId>(i);
            if (pid == actor) continue;
            origCounts[pid] = st2.zones.hand(pid).size();
            while (!st2.zones.hand(pid).empty()) {
                const CardId c = st2.zones.hand(pid).front();
                hiddenPool.push_back(c);
                (void)st2.zones.moveCard(c, CardLocation::hand(pid), CardLocation::discardPile());
            }
        }
        const size_t origDrawCount = st2.zones.drawPile().size();
        while (!st2.zones.drawPile().empty()) {
            const CardId c = st2.zones.drawPile().front();
            hiddenPool.push_back(c);
            (void)st2.zones.moveCard(c, CardLocation::drawPile(), CardLocation::discardPile());
        }
        std::reverse(hiddenPool.begin(), hiddenPool.end()); // 颠倒所有暗牌归属与牌堆顺序
        size_t cursor = 0;
        for (int i = 1; i <= st2.playerCount; ++i) {
            const PlayerId pid = static_cast<PlayerId>(i);
            if (pid == actor) continue;
            for (size_t k = 0; k < origCounts[pid]; ++k) {
                (void)st2.zones.moveCard(hiddenPool[cursor++], CardLocation::discardPile(), CardLocation::hand(pid));
            }
        }
        for (size_t k = 0; k < origDrawCount; ++k) {
            (void)st2.zones.moveCard(hiddenPool[cursor++], CardLocation::discardPile(), CardLocation::drawPile());
        }
        // 在经典模式下，额外篡改未亮明他家真实 identity（不改公开标记）
        if (mode == MatchMode::Classic) {
            for (int i = 2; i <= st2.playerCount; ++i) {
                const PlayerId pid = static_cast<PlayerId>(i);
                if (pid == actor) continue;
                auto& p = st2.player(pid);
                if (!p.revealedLoyal && !p.revealedRebel) {
                    p.identity = (p.identity == ID_FP) ? ID_ZP : ID_FP;
                }
            }
        }

        const PlayerObservation obs1 = e1.buildObservation(actor);
        const PlayerObservation obs2 = e2.buildObservation(actor);
        PIG_CHECK(obs1.viewerHand == obs2.viewerHand, "viewerHand unchanged");
        PIG_CHECK(obs1.drawPileCount == obs2.drawPileCount, "drawPileCount unchanged");
        PIG_CHECK(obs1.publicDiscardPile == obs2.publicDiscardPile, "publicDiscardPile unchanged");

        const auto legal1 = GameEngine::listLegalPlayCommands(e1.state(), actor);
        const auto legal2 = GameEngine::listLegalPlayCommands(e2.state(), actor);
        PIG_CHECK(legal1 == legal2, "legal commands independent of hidden info");

        SmartPolicy p1, p2;
        p1.resetMatch(mode, cfg.playerCount);
        p2.resetMatch(mode, cfg.playerCount);
        std::mt19937_64 r1(999), r2(999);
        const PolicyDecision d1 = p1.decidePlay(obs1, legal1, r1);
        const PolicyDecision d2 = p2.decidePlay(obs2, legal2, r2);
        PIG_CHECK(d1.command == d2.command,
                  std::string("hidden info tampering yields 100% identical AI decision (mode=") +
                  (mode == MatchMode::TeamBattle ? "Team" : "Classic") + ")");
    }
}

void testSimStateDifferentialAgainstEngine() {
    // 抽样 200 个真实对局状态，验证 SimState 与真实 GameEngine 在距离、射程、终局与确定性动作上的 100% 一致性
    int sampledStates = 0;
    int deterministicActionsChecked = 0;

    for (uint64_t seed = 1000; seed < 1020 && sampledStates < 200; ++seed) {
        MatchConfig cfg{};
        cfg.mode = (seed % 2 == 0) ? MatchMode::TeamBattle : MatchMode::Classic;
        cfg.playerCount = (cfg.mode == MatchMode::TeamBattle) ? 10 : 6;
        cfg.masterSeed = seed;
        cfg.silentLog = true;

        GameEngine engine;
        engine.setDefaultPolicy(std::make_unique<HeuristicPolicy>());
        engine.initMatch(cfg);

        int steps = 0;
        while (!engine.isGameOver() && steps < 60 && sampledStates < 200) {
            if (engine.state().phase == TurnPhase::Play) {
                const PlayerId actor = engine.state().currentPlayer;
                const PlayerObservation obs = engine.buildObservation(actor);
                const SimState sim = SimState::fromObservation(obs);
                sampledStates++;

                // 1. 距离矩阵与攻击范围 100% 一致
                for (int a = 1; a <= engine.state().playerCount; ++a) {
                    const PlayerId pa = static_cast<PlayerId>(a);
                    PIG_CHECK(sim.attackRange(pa) == GameEngine::attackRange(engine.state(), pa),
                              "SimState attackRange matches GameEngine");
                    for (int b = 1; b <= engine.state().playerCount; ++b) {
                        const PlayerId pb = static_cast<PlayerId>(b);
                        PIG_CHECK(sim.distance(pa, pb) == GameEngine::computeDistance(engine.state(), pa, pb),
                                  "SimState distance matches GameEngine");
                    }
                }

                // 2. 终局状态一致（团战全量一致，经典非终局阶段均为 Ongoing）
                const auto engTerm = GameEngine::checkTerminal(engine.state());
                const auto simTerm = sim.checkTerminal();
                PIG_CHECK(simTerm.termination == engTerm.termination, "SimState terminal matches GameEngine");

                // 3. 确定性单卡动作差分检验（桃、酒、装备）
                const auto legal = GameEngine::listLegalPlayCommands(engine.state(), actor);
                for (const auto& cmd : legal) {
                    if (cmd.type != CommandType::PlayCard) continue;
                    const char eff = (cmd.asType != 0) ? cmd.asType : cardType(cmd.cardId);
                    if (eff != 'P' && eff != 'Z' && eff != 'E') continue;

                    SimState simAfter = sim;
                    simAfter.applyDeterministic(cmd, true, false);

                    // 在真实引擎上施加同一条命令并比对关键确定性结果
                    engine.applyCommand(cmd);
                    const auto& realActor = engine.state().player(actor);
                    const SimPlayer* sp = simAfter.findPlayer(actor);
                    PIG_CHECK(sp != nullptr, "sim player exists");
                    if (sp) {
                        PIG_CHECK(sp->hp == realActor.hp, "differential HP match for deterministic card");
                        PIG_CHECK(sp->wineBuff == realActor.wineBuff, "differential wineBuff match");
                        PIG_CHECK(sp->weapon == engine.state().zones.equipSlot(actor, kEquipSlotWeapon),
                                  "differential weapon slot match");
                        PIG_CHECK(sp->armor == engine.state().zones.equipSlot(actor, kEquipSlotArmor),
                                  "differential armor slot match");
                    }
                    deterministicActionsChecked++;
                    break;
                }
            }
            engine.step();
            steps++;
        }
    }
    PIG_CHECK(sampledStates >= 200, "sampled >= 200 real states for differential test, actual=" + std::to_string(sampledStates));
    PIG_CHECK(deterministicActionsChecked >= 20, "checked >= 20 deterministic card actions, actual=" + std::to_string(deterministicActionsChecked));
}

void testBudgetAndResponsePassFallback() {
    MatchConfig cfg{};
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 4242;
    cfg.silentLog = true;

    GameEngine e;
    e.initMatch(cfg);
    while (!e.isGameOver() && e.state().phase != TurnPhase::Play) e.step();
    const PlayerId actor = e.state().currentPlayer;
    const PlayerObservation obs = e.buildObservation(actor);
    const auto legal = GameEngine::listLegalPlayCommands(e.state(), actor);

    // 极端预算：maxNodes=1, maxMs=0
    SearchBudget tight{ 2, 1, 0, true };
    TeamAlphaBetaPolicy teamPol(tight);
    ClassicBeliefPolicy clsPol(tight);
    std::mt19937_64 rng(7);

    const auto d1 = teamPol.decidePlay(obs, legal, rng);
    PIG_CHECK(std::find(legal.begin(), legal.end(), d1.command) != legal.end(),
              "TeamAlphaBetaPolicy tight budget returns legal command");
    const auto d2 = clsPol.decidePlay(obs, legal, rng);
    PIG_CHECK(std::find(legal.begin(), legal.end(), d2.command) != legal.end(),
              "ClassicBeliefPolicy tight budget returns legal command");

    // 全部 7 种响应上下文均含显式 Decline 且回退 100% 合法
    for (ResponseKind rk : { ResponseKind::Wuxie, ResponseKind::Dodge, ResponseKind::DuelKill,
                             ResponseKind::AoeKill, ResponseKind::AoeDodge, ResponseKind::DyingPeach,
                             ResponseKind::KunkunWake }) {
        ResponseContext ctx{};
        ctx.kind = rk;
        ctx.source = PlayerId{1};
        ctx.subject = actor;
        const auto legalResp = GameEngine::listLegalResponses(e.state(), actor, ctx);
        PIG_CHECK(!legalResp.empty() && legalResp.back().type == CommandType::Decline,
                  "listLegalResponses always includes explicit Decline");
        const auto rd1 = teamPol.decideResponse(obs, ctx, legalResp, rng);
        const auto rd2 = clsPol.decideResponse(obs, ctx, legalResp, rng);
        PIG_CHECK(std::find(legalResp.begin(), legalResp.end(), rd1.command) != legalResp.end(),
                  "team response decision in legal set");
        PIG_CHECK(std::find(legalResp.begin(), legalResp.end(), rd2.command) != legalResp.end(),
                  "classic response decision in legal set");
    }
}

void testTeamBattleSmokeWithSmartPolicy() {
    // 启用 SmartPolicy 跑 40 局团战，验证 B-13 & B-14 彻底修复（零崩溃、零非法友军单点攻击、162 牌严守恒）
    for (uint64_t g = 0; g < 40; ++g) {
        MatchConfig cfg{};
        cfg.matchId = 5000 + g;
        cfg.mode = MatchMode::TeamBattle;
        cfg.masterSeed = 880000ULL + g;
        cfg.silentLog = true;

        GameEngine e;
        e.setDefaultPolicy(std::make_unique<SmartPolicy>());
        e.initMatch(cfg);

        while (!e.isGameOver()) {
            const CommandResult r = e.step();
            for (const auto& ev : r.events) {
                if ((ev.type == EventType::PlayKill || ev.type == EventType::Duel ||
                     ev.type == EventType::Dismantle || ev.type == EventType::Steal ||
                     ev.type == EventType::DelayedPlace) &&
                    ev.actor.has_value() && ev.target.has_value() && *ev.actor != *ev.target) {
                    PIG_CHECK(!GameEngine::isAlly(e.state(), *ev.actor, *ev.target),
                              "TeamBattle SmartPolicy never targets teammate directly");
                }
            }
            std::string err;
            PIG_CHECK(GameEngine::validateCardIntegrity(e.state(), &err), "card integrity: " + err);
            PIG_CHECK(GameEngine::validateTeamSlots(e.state(), &err), "team slots: " + err);
        }
        PIG_CHECK(e.result().termination != MatchTermination::AbortedByStepCap,
                  "TeamBattle SmartPolicy completes without step cap");
    }
}

// ==================== 配对种子统计学基准测试（P1-4 & P1-8） ====================
struct PairedStats {
    int pairs = 0;
    int winsA = 0;
    int winsB = 0;
    int draws = 0;
    std::vector<double> pairDiffs; // 每对配对净胜差 d_i = scoreA_pair - scoreB_pair in [-1, +1]
    std::vector<double> decisionUs;
};

void printPairedStats(const std::string& label, const PairedStats& st, double elapsedSec) {
    const int totalGames = st.winsA + st.winsB + st.draws;
    const double winRate = totalGames > 0 ? (static_cast<double>(st.winsA) + 0.5 * st.draws) / totalGames : 0.0;

    // Wilson 95% 置信区间（z = 1.96）
    const double z = 1.96;
    const double n = static_cast<double>(totalGames);
    const double denom = 1.0 + z * z / n;
    const double center = (winRate + z * z / (2.0 * n)) / denom;
    const double halfW = (z / denom) * std::sqrt((winRate * (1.0 - winRate) / n) + (z * z / (4.0 * n * n)));
    const double wLo = std::clamp(center - halfW, 0.0, 1.0);
    const double wHi = std::clamp(center + halfW, 0.0, 1.0);

    // 配对均差与 95% CI + 双侧正态近似 p 值
    double meanD = 0.0;
    for (double d : st.pairDiffs) meanD += d;
    if (!st.pairDiffs.empty()) meanD /= static_cast<double>(st.pairDiffs.size());
    double varD = 0.0;
    for (double d : st.pairDiffs) varD += (d - meanD) * (d - meanD);
    if (st.pairDiffs.size() > 1) varD /= static_cast<double>(st.pairDiffs.size() - 1);
    const double seD = st.pairDiffs.empty() ? 0.0 : std::sqrt(varD / static_cast<double>(st.pairDiffs.size()));
    const double ciLo = meanD - 1.96 * seD;
    const double ciHi = meanD + 1.96 * seD;
    const double zStat = (seD > 1e-12) ? (meanD / seD) : (meanD > 0 ? 10.0 : 0.0);
    const double pVal = std::erfc(std::abs(zStat) / std::sqrt(2.0));

    double p50 = 0.0, p95 = 0.0, p99 = 0.0;
    if (!st.decisionUs.empty()) {
        auto sorted = st.decisionUs;
        std::sort(sorted.begin(), sorted.end());
        auto pct = [&](double q) {
            const size_t idx = static_cast<size_t>(q * static_cast<double>(sorted.size() - 1));
            return sorted[idx] / 1000.0; // ms
        };
        p50 = pct(0.50); p95 = pct(0.95); p99 = pct(0.99);
    }

    std::cout << std::fixed << std::setprecision(3)
              << "[BENCH] " << label
              << " | games=" << totalGames << " (W:" << st.winsA << " L:" << st.winsB << " D:" << st.draws << ")"
              << " | score=" << (winRate * 100.0) << "% Wilson95%[" << (wLo * 100.0) << "%, " << (wHi * 100.0) << "%]"
              << " | pairedDiff=" << meanD << " CI95%[" << ciLo << ", " << ciHi << "] p=" << std::scientific << pVal << std::fixed
              << " | stepMs(P50/P95/P99)=" << p50 << "/" << p95 << "/" << p99
              << " | throughput=" << (elapsedSec > 0 ? totalGames / elapsedSec : 0.0) << " games/s\n";
}

std::unique_ptr<IAIPolicy> makePolicyByTag(const std::string& tag) {
    if (tag == "Random")    return std::make_unique<RandomPolicy>();
    if (tag == "Heuristic") return std::make_unique<HeuristicPolicy>();
    return std::make_unique<SmartPolicy>();
}

void runTeamBenchmark(const std::string& polA, const std::string& polB, int pairs) {
    PairedStats stats{};
    stats.pairs = pairs;
    const auto t0 = std::chrono::steady_clock::now();

    for (int i = 0; i < pairs; ++i) {
        const uint64_t seed = 910000ULL + static_cast<uint64_t>(i);
        double pairNet = 0.0;

        for (int swapSide = 0; swapSide < 2; ++swapSide) {
            MatchConfig cfg{};
            cfg.mode = MatchMode::TeamBattle;
            cfg.masterSeed = seed;
            cfg.silentLog = true;

            GameEngine e;
            for (PlayerId pid = 1; pid <= 5; ++pid) {
                e.setPlayerPolicy(pid, makePolicyByTag(swapSide == 0 ? polA : polB));
            }
            for (PlayerId pid = 6; pid <= 10; ++pid) {
                e.setPlayerPolicy(pid, makePolicyByTag(swapSide == 0 ? polB : polA));
            }
            e.initMatch(cfg);

            while (!e.isGameOver()) {
                const bool measureStep = (e.state().phase == TurnPhase::Play);
                const auto s0 = measureStep ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
                e.step();
                if (measureStep) {
                    const auto s1 = std::chrono::steady_clock::now();
                    stats.decisionUs.push_back(static_cast<double>(
                        std::chrono::duration_cast<std::chrono::microseconds>(s1 - s0).count()));
                }
            }
            PIG_CHECK(e.result().termination != MatchTermination::AbortedByStepCap, "bench team no step cap");

            const TeamId teamA = (swapSide == 0) ? TeamId::Red : TeamId::Blue;
            if (e.result().isDraw) {
                stats.draws++;
            } else if (e.result().winnerTeam == teamA) {
                stats.winsA++;
                pairNet += 0.5;
            } else {
                stats.winsB++;
                pairNet -= 0.5;
            }
        }
        stats.pairDiffs.push_back(pairNet);
    }

    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printPairedStats("5v5 " + polA + " vs " + polB, stats, sec);

    if (polA == "Smart" && polB == "Random") {
        const double total = static_cast<double>(stats.winsA + stats.winsB + stats.draws);
        const double wr = (stats.winsA + 0.5 * stats.draws) / total;
        PIG_CHECK(wr >= 0.65, "5v5 Smart vs Random winrate >= 65%, actual=" + std::to_string(wr * 100.0));
    }
}

void runClassicIdentityBenchmark(Identity targetId, const std::string& polA, const std::string& polB, int pairs) {
    // 经典模式 7 人局（1主 2忠 3反 1内）：对 targetId 对应槽位分别配对切换 polA 与 polB，其余槽位均运行基线 Heuristic
    PairedStats stats{};
    stats.pairs = pairs;
    const auto t0 = std::chrono::steady_clock::now();

    auto identityWon = [](const MatchResult& res, Identity id) -> int {
        if (res.isDraw) return 0; // draw
        if (id == ID_MP || id == ID_ZP) return (res.winnerLabel == "主猪") ? 1 : -1;
        if (id == ID_FP)                return (res.winnerLabel == "反猪") ? 1 : -1;
        return (res.winnerLabel == "内奸") ? 1 : -1;
    };

    for (int i = 0; i < pairs; ++i) {
        const uint64_t seed = 950000ULL + static_cast<uint64_t>(targetId) * 10000ULL + static_cast<uint64_t>(i);
        double scoreA = 0.5, scoreB = 0.5;

        for (int arm = 0; arm < 2; ++arm) {
            MatchConfig cfg{};
            cfg.mode = MatchMode::Classic;
            cfg.playerCount = 7;
            cfg.masterSeed = seed;
            cfg.silentLog = true;
            cfg.useFixedIdentities = true;
            cfg.fixedIdentities = { ID_MP, ID_ZP, ID_ZP, ID_FP, ID_FP, ID_FP, ID_NJ };

            GameEngine e;
            e.setDefaultPolicy(std::make_unique<HeuristicPolicy>());
            // 为对应 targetId 的全部槽位装配待测策略或对照策略
            const std::string& usePol = (arm == 0) ? polA : polB;
            for (PlayerId pid = 1; pid <= 7; ++pid) {
                if (cfg.fixedIdentities[pid - 1] == targetId) {
                    e.setPlayerPolicy(pid, makePolicyByTag(usePol));
                }
            }
            e.initMatch(cfg);

            while (!e.isGameOver()) {
                const bool measureStep = (e.state().phase == TurnPhase::Play);
                const auto s0 = measureStep ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
                e.step();
                if (measureStep) {
                    const auto s1 = std::chrono::steady_clock::now();
                    stats.decisionUs.push_back(static_cast<double>(
                        std::chrono::duration_cast<std::chrono::microseconds>(s1 - s0).count()));
                }
            }
            PIG_CHECK(e.result().termination != MatchTermination::AbortedByStepCap, "bench classic no step cap");

            const int w = identityWon(e.result(), targetId);
            const double sc = (w > 0) ? 1.0 : (w == 0 ? 0.5 : 0.0);
            if (arm == 0) {
                scoreA = sc;
                if (w > 0) stats.winsA++;
                else if (w < 0) stats.winsB++;
                else stats.draws++;
            } else {
                scoreB = sc;
            }
        }
        stats.pairDiffs.push_back(scoreA - scoreB);
    }

    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printPairedStats(std::string("Classic[") + identityName(targetId) + "] " + polA + " vs " + polB, stats, sec);
}

} // namespace

int main(int argc, char** argv) {
    Logger::instance().configureFile("");
    Logger::instance().setLevel(LogLevel::Error);

    bool runBench = false;
    int benchPairs = 200;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--bench") == 0) runBench = true;
        if (std::strcmp(argv[i], "--pairs") == 0 && i + 1 < argc) {
            benchPairs = std::atoi(argv[++i]);
        }
    }

    pig_test::LeakGuard leakGuard;
    {
        testHypergeometricProbabilities();
        testHiddenInfoVisibilityIsolation();
        testSimStateDifferentialAgainstEngine();
        testBudgetAndResponsePassFallback();
        testTeamBattleSmokeWithSmartPolicy();

        if (runBench) {
            runTeamBenchmark("Smart", "Random", benchPairs);
            runTeamBenchmark("Smart", "Heuristic", benchPairs);
            const int clsPairs = (std::max)(40, benchPairs / 2);
            runClassicIdentityBenchmark(ID_MP, "Smart", "Random", clsPairs);
            runClassicIdentityBenchmark(ID_ZP, "Smart", "Random", clsPairs);
            runClassicIdentityBenchmark(ID_FP, "Smart", "Random", clsPairs);
            runClassicIdentityBenchmark(ID_NJ, "Smart", "Random", clsPairs);
        }
    }

    Logger::instance().clearRing();
    if (!leakGuard.verifyZeroLeaks()) {
        pig_test::failureCount()++;
    }

    if (pig_test::failureCount() != 0) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " / " << pig_test::checkCount() << " AI checks failed\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount() << " AI checks passed (0 leaks)\n";
    return 0;
}
