#include <filesystem>
#include <iostream>
#include <string>

#include "ai/ai_engine.h"
#include "core/game_engine.h"
#include "core/logger.h"
#include "core/rng.h"
#include "team/betting_system.h"
#include "team/settlement.h"
#include "tests/test_harness.h"

namespace {

using namespace pig;

void runClassicSmoke20() {
    SearchBudget budget{};
    budget.deterministicMode = true;
    budget.maxMs = 0;

    GameEngine engine;
    engine.setDefaultPolicy(createAIPolicy(AIPolicyKind::ClassicBelief, budget));

    for (int g = 0; g < 20; ++g) {
        MatchConfig cfg{};
        cfg.matchId             = static_cast<uint64_t>(g + 1);
        cfg.mode                = MatchMode::Classic;
        cfg.masterSeed          = 20260518ULL + static_cast<uint64_t>(g);
        cfg.playerCount         = 5 + (g % 6);
        cfg.maxRounds           = 60;
        cfg.maxSteps            = 30000;
        cfg.deterministicSearch = true;
        cfg.silentLog           = true;

        engine.initMatch(cfg);
        std::string err;
        PIG_CHECK(GameEngine::validateCardIntegrity(engine.state(), &err),
                  "classic smoke init card integrity: " + err);

        while (!engine.isGameOver()) {
            engine.step();
            err.clear();
            PIG_CHECK(GameEngine::validateCardIntegrity(engine.state(), &err),
                      "classic smoke step card integrity: " + err);
        }

        PIG_CHECK(engine.result().termination != MatchTermination::AbortedByStepCap,
                  "classic smoke must finish before step cap");
    }
}

void runTeamBattleSmoke20() {
    SearchBudget budget{};
    budget.deterministicMode = true;
    budget.maxMs = 0;

    GameEngine engine;
    engine.setDefaultPolicy(createAIPolicy(AIPolicyKind::TeamAlphaBeta, budget));
    CharacterPicker picker;

    for (int g = 0; g < 20; ++g) {
        const uint64_t seed = 20260900ULL + static_cast<uint64_t>(g);
        std::mt19937_64 pickRng(deriveSubSeed(seed, kRngDomainBetSetup, 1));
        std::array<PigCharacter, 5> red{}, blue{};
        picker.pick(pickRng, red, blue);

        MatchConfig cfg{};
        cfg.matchId             = static_cast<uint64_t>(100 + g);
        cfg.mode                = MatchMode::TeamBattle;
        cfg.masterSeed          = seed;
        cfg.playerCount         = 10;
        cfg.maxRounds           = 20;
        cfg.maxSteps            = 50000;
        cfg.useFixedCharacters  = true;
        cfg.useFixedTeamOrder   = true;
        cfg.deterministicSearch = true;
        cfg.silentLog           = true;
        for (size_t i = 0; i < 5; ++i) {
            cfg.fixedCharacters[i]     = red[i];
            cfg.fixedCharacters[i + 5] = blue[i];
        }

        engine.initMatch(cfg);
        std::string err;
        PIG_CHECK(GameEngine::validateCardIntegrity(engine.state(), &err),
                  "team smoke init card integrity: " + err);
        PIG_CHECK(GameEngine::validateTeamSlots(engine.state(), &err),
                  "team smoke init slots: " + err);

        while (!engine.isGameOver()) {
            const CommandResult cr = engine.step();
            for (const auto& ev : cr.events) {
                if (!ev.isFriendlySplash &&
                    (ev.type == EventType::PlayKill || ev.type == EventType::Duel ||
                     ev.type == EventType::Dismantle || ev.type == EventType::Steal ||
                     ev.type == EventType::FireAttack) &&
                    ev.actor.has_value() && ev.target.has_value()) {
                    PIG_CHECK(!GameEngine::isAlly(engine.state(), *ev.actor, *ev.target),
                              "team smoke forbids friendly-fire direct hostile actions");
                }
            }
            err.clear();
            PIG_CHECK(GameEngine::validateTeamSlots(engine.state(), &err),
                      "team smoke step slots: " + err);
            PIG_CHECK(GameEngine::validateCardIntegrity(engine.state(), &err),
                      "team smoke step card integrity: " + err);
        }

        PIG_CHECK(engine.result().termination != MatchTermination::AbortedByStepCap,
                  "team smoke must finish before step cap");
    }
}

void runStatsSmoke() {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "pig_v2_smoke_stats";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    StatsStore store;
    store.load(dir.u8string());
    MatchResult mr{};
    mr.mode        = MatchMode::TeamBattle;
    mr.termination = MatchTermination::Normal;
    mr.winnerTeam  = TeamId::Red;
    mr.isDraw      = false;
    PlayerMatchStats ps{};
    ps.id = 1; ps.character = CHAR_CUIPI; ps.team = TeamId::Red;
    ps.alive = true; ps.accumKills = 1; ps.accumDamage = 4; ps.accumCards = 9; ps.accumRounds = 5;
    mr.playerStats.push_back(ps);

    PIG_CHECK(store.recordMatch(mr), "smoke stats records normal match");
    PIG_CHECK(store.save(dir.u8string()), "smoke stats saves atomically");

    StatsStore reload;
    const auto rep = reload.load(dir.u8string());
    PIG_CHECK(rep.status == StatsLoadStatus::Ok && reload.data().totalMatches == 1 &&
              reload.data().chars[CHAR_CUIPI].wins == 1,
              "smoke stats reloads cleanly");

    std::filesystem::remove_all(dir, ec);
}

} // namespace

int main() {
    Logger::instance().setLevel(LogLevel::Error);
    pig_test::LeakGuard leakGuard;

    runClassicSmoke20();
    runTeamBattleSmoke20();
    runStatsSmoke();

    Logger::instance().clearRing();
    Logger::instance().configureFile("");

    const bool leakFree = leakGuard.verifyZeroLeaks();
    if (pig_test::failureCount() > 0 || !leakFree) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " smoke check(s) failed\n";
        return 1;
    }
    std::cout << "PASS: 40-game smoke simulation checks passed ("
              << pig_test::checkCount() << " checks, 0 leaks)\n";
    return 0;
}
