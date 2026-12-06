#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <mach/task_info.h>
#endif

#include "ai/ai_engine.h"
#include "core/game_engine.h"
#include "core/logger.h"
#include "core/replay.h"
#include "team/betting_system.h"
#include "tests/test_harness.h"

namespace {

using namespace pig;

size_t getPrivateUsageBytes(const char** outMetricName = nullptr) {
#ifdef _WIN32
    if (outMetricName) *outMetricName = "PrivateUsage";
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                             sizeof(pmc))) {
        return static_cast<size_t>(pmc.PrivateUsage);
    }
    return 0;
#elif defined(__APPLE__)
    if (outMetricName) *outMetricName = "phys_footprint";
    task_vm_info_data_t vmInfo{};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(),
                  TASK_VM_INFO,
                  reinterpret_cast<task_info_t>(&vmInfo),
                  &count) == KERN_SUCCESS) {
        return static_cast<size_t>(vmInfo.phys_footprint);
    }
    return 0;
#elif defined(__linux__)
    if (outMetricName) *outMetricName = "RssAnon";
    std::ifstream in("/proc/self/status");
    if (!in) return 0;
    size_t rssAnonBytes = 0;
    size_t vmRssBytes   = 0;
    std::string line;
    while (std::getline(in, line)) {
        auto parseKbField = [&](const char* prefix, size_t& outBytes) {
            const size_t plen = std::char_traits<char>::length(prefix);
            if (line.compare(0, plen, prefix) == 0) {
                std::istringstream iss(line.substr(plen));
                uint64_t kb = 0;
                if (iss >> kb) {
                    outBytes = static_cast<size_t>(kb * 1024ULL);
                }
            }
        };
        parseKbField("RssAnon:", rssAnonBytes);
        parseKbField("VmRSS:", vmRssBytes);
    }
    if (rssAnonBytes > 0) {
        if (outMetricName) *outMetricName = "RssAnon";
        return rssAnonBytes;
    }
    if (vmRssBytes > 0) {
        if (outMetricName) *outMetricName = "VmRSS";
        return vmRssBytes;
    }
    return 0;
#else
    if (outMetricName) *outMetricName = "unsupported";
    return 0;
#endif
}

struct ModeStressStats {
    int      games               = 0;
    int      normalEnd           = 0;
    int      roundLimitEnd       = 0;
    int      stepCapAborts       = 0;
    int      cardIntegrityErrors = 0;
    int      slotErrors          = 0;
    int      friendlyDirectHits  = 0;
    uint64_t totalSteps          = 0;
    double   elapsedSec          = 0.0;
};

ModeStressStats runStressMode(MatchMode mode, int numGames, uint64_t seedBase, bool verifyReplaySamples) {
    ModeStressStats st{};
    st.games = numGames;

    SearchBudget budget{};
    budget.deterministicMode = true;
    budget.maxMs = 0;

    GameEngine engine;
    engine.setDefaultPolicy(createAIPolicy(
        (mode == MatchMode::TeamBattle) ? AIPolicyKind::TeamAlphaBeta : AIPolicyKind::ClassicBelief,
        budget));

    const auto t0 = std::chrono::steady_clock::now();
    CharacterPicker picker;

    for (int g = 0; g < numGames; ++g) {
        const uint64_t seed = seedBase + static_cast<uint64_t>(g);
        MatchConfig cfg{};
        cfg.matchId             = static_cast<uint64_t>(g + 1);
        cfg.mode                = mode;
        cfg.masterSeed          = seed;
        cfg.deterministicSearch = true;
        cfg.silentLog           = true;
        cfg.recordReplay        = verifyReplaySamples && (g < 10);

        if (mode == MatchMode::TeamBattle) {
            cfg.playerCount       = 10;
            cfg.maxRounds         = 20;
            cfg.maxSteps          = 50000;
            cfg.useFixedCharacters = true;
            cfg.useFixedTeamOrder  = true;
            std::mt19937_64 pickRng(deriveSubSeed(seed, kRngDomainBetSetup, 1));
            std::array<PigCharacter, 5> red{}, blue{};
            picker.pick(pickRng, red, blue);
            for (size_t i = 0; i < 5; ++i) {
                cfg.fixedCharacters[i]     = red[i];
                cfg.fixedCharacters[i + 5] = blue[i];
            }
        } else {
            cfg.playerCount = 5 + (g % 6); // 5..10 人全覆盖
            cfg.maxRounds   = 60;
            cfg.maxSteps    = 30000;
        }

        engine.initMatch(cfg);
        while (!engine.isGameOver()) {
            const CommandResult cr = engine.step();
            ++st.totalSteps;

            if (mode == MatchMode::TeamBattle) {
                for (const auto& ev : cr.events) {
                    if (!ev.isFriendlySplash &&
                        (ev.type == EventType::PlayKill || ev.type == EventType::Duel ||
                         ev.type == EventType::FireAttack || ev.type == EventType::Dismantle ||
                         ev.type == EventType::Steal) &&
                        ev.actor.has_value() && ev.target.has_value()) {
                        if (GameEngine::isAlly(engine.state(), *ev.actor, *ev.target)) {
                            ++st.friendlyDirectHits;
                        }
                    }
                }
            }
        }

        const MatchResult& mr = engine.result();
        if (mr.termination == MatchTermination::Normal) ++st.normalEnd;
        else if (mr.termination == MatchTermination::RoundLimit) ++st.roundLimitEnd;
        else ++st.stepCapAborts;

        std::string err;
        if (!GameEngine::validateCardIntegrity(engine.state(), &err)) {
            ++st.cardIntegrityErrors;
        }
        if (mode == MatchMode::TeamBattle && !GameEngine::validateTeamSlots(engine.state(), &err)) {
            ++st.slotErrors;
        }

        // 抽样校验同种子确定性重放（含 ReplayHeader/Footer 元信息与终局哈希 100% 一致）
        if (cfg.recordReplay) {
            GameEngine replayEng;
            replayEng.setDefaultPolicy(createAIPolicy(
                (mode == MatchMode::TeamBattle) ? AIPolicyKind::TeamAlphaBeta : AIPolicyKind::ClassicBelief,
                budget));
            replayEng.initMatch(cfg);
            while (!replayEng.isGameOver()) {
                replayEng.step();
            }
            const auto& r1 = engine.replayLog();
            const auto& r2 = replayEng.replayLog();
            PIG_CHECK(r1.footer.finalStateHash == r2.footer.finalStateHash &&
                      r1.footer.finalStateHash == mr.finalStateHash &&
                      r1.footer.termination == r2.footer.termination &&
                      r1.footer.winnerTeam == r2.footer.winnerTeam &&
                      r1.commands.size() == r2.commands.size(),
                      "deterministic replay mismatch for seed " + std::to_string(seed));
        }
    }

    const auto t1 = std::chrono::steady_clock::now();
    st.elapsedSec = std::chrono::duration<double>(t1 - t0).count();
    return st;
}

} // namespace

int main(int argc, char** argv) {
    Logger::instance().setLevel(LogLevel::Error);

    // Release 下默认双模式各 1000 局（可用 --games 10000 扩至双模式各 10000 局）；
    // Debug / ASan 下默认各 150 局保证快速通过（仍可用 --games 显式放大）
#if defined(_DEBUG) || !defined(NDEBUG) || defined(PIG_CRT_LEAK_CHECK)
    int gamesPerMode = 150;
#else
    int gamesPerMode = 1000;
#endif
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--games" && i + 1 < argc) {
            gamesPerMode = std::max(10, std::stoi(argv[++i]));
        }
    }

    pig_test::LeakGuard leakGuard;

    // 预热分配器后采集内存基线
    (void)runStressMode(MatchMode::Classic, 20, 900000ULL, false);
    (void)runStressMode(MatchMode::TeamBattle, 20, 910000ULL, false);
    const char* memMetricBefore = "unknown";
    const size_t memBeforeBytes = getPrivateUsageBytes(&memMetricBefore);

    const ModeStressStats classic = runStressMode(MatchMode::Classic, gamesPerMode, 1000001ULL, true);
    const ModeStressStats team    = runStressMode(MatchMode::TeamBattle, gamesPerMode, 2000001ULL, true);

    const char* memMetricAfter = "unknown";
    const size_t memAfterBytes = getPrivateUsageBytes(&memMetricAfter);
    const int64_t memDeltaBytes = static_cast<int64_t>(memAfterBytes) - static_cast<int64_t>(memBeforeBytes);
    const double  memDeltaMb    = static_cast<double>(memDeltaBytes) / (1024.0 * 1024.0);

    PIG_CHECK(classic.stepCapAborts == 0, "Classic stress: zero AbortedByStepCap");
    PIG_CHECK(classic.cardIntegrityErrors == 0, "Classic stress: zero card ownership errors");
    PIG_CHECK(team.stepCapAborts == 0, "TeamBattle stress: zero AbortedByStepCap");
    PIG_CHECK(team.cardIntegrityErrors == 0, "TeamBattle stress: zero card ownership errors");
    PIG_CHECK(team.slotErrors == 0, "TeamBattle stress: zero team slot errors");
    PIG_CHECK(team.friendlyDirectHits == 0, "TeamBattle stress: zero friendly-fire direct attacks");
    PIG_CHECK(memBeforeBytes > 0,
              std::string("Post-warmup memory baseline (") + memMetricBefore + ") must be non-zero");
    PIG_CHECK(memAfterBytes > 0,
              std::string("Post-stress memory sample (") + memMetricAfter + ") must be non-zero");

#if !defined(_DEBUG) && defined(NDEBUG) && !defined(PIG_CRT_LEAK_CHECK) && !defined(__SANITIZE_ADDRESS__)
    constexpr int64_t kMaxReleaseMemGrowthBytes = 5LL * 1024LL * 1024LL;
    PIG_CHECK(memDeltaBytes < kMaxReleaseMemGrowthBytes,
              std::string("Release ") + memMetricAfter + " growth must be < 5.0 MiB");
#endif

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "=== Stress Report (gamesPerMode=" << gamesPerMode << ") ===\n";
    std::cout << "Classic    | games=" << classic.games
              << " (Normal:" << classic.normalEnd << " RoundLimit:" << classic.roundLimitEnd
              << " Aborts:" << classic.stepCapAborts << ")"
              << " | cardErr=" << classic.cardIntegrityErrors
              << " | steps=" << classic.totalSteps
              << " | time=" << classic.elapsedSec << "s ("
              << (classic.elapsedSec > 0.0 ? classic.games / classic.elapsedSec : 0.0) << " games/s)\n";
    std::cout << "TeamBattle | games=" << team.games
              << " (Normal:" << team.normalEnd << " RoundLimit:" << team.roundLimitEnd
              << " Aborts:" << team.stepCapAborts << ")"
              << " | cardErr=" << team.cardIntegrityErrors
              << " | slotErr=" << team.slotErrors
              << " | ffErr=" << team.friendlyDirectHits
              << " | steps=" << team.totalSteps
              << " | time=" << team.elapsedSec << "s ("
              << (team.elapsedSec > 0.0 ? team.games / team.elapsedSec : 0.0) << " games/s)\n";
    std::cout << "Memory     | " << memMetricAfter
              << " before=" << (static_cast<double>(memBeforeBytes) / (1024.0 * 1024.0))
              << " MiB (" << memBeforeBytes << " B)"
              << " | after=" << (static_cast<double>(memAfterBytes) / (1024.0 * 1024.0))
              << " MiB (" << memAfterBytes << " B)"
              << " | delta=" << memDeltaMb << " MiB (" << memDeltaBytes << " B)\n";

    Logger::instance().clearRing();
    Logger::instance().configureFile("");

    const bool leakFree = leakGuard.verifyZeroLeaks();
    if (pig_test::failureCount() > 0 || !leakFree) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " stress check(s) failed.\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount() << " stress checks passed (0 leaks)\n";
    return 0;
}
