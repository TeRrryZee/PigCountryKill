#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "ai/ai_engine.h"
#include "core/game_engine.h"
#include "core/logger.h"
#include "core/rng.h"
#include "team/betting_system.h"
#include "tests/test_harness.h"

namespace {

using namespace pig;

struct MatchSample {
    std::array<PigCharacter, 5> red{};
    std::array<PigCharacter, 5> blue{};
    double                      actualRedOutcome = 0.5; // 1.0=Red, 0.0=Blue, 0.5=Draw
};

struct EvalMetrics {
    double brierScore   = 0.0;
    double pearsonR     = 0.0;
    double avgRedProb   = 0.0;
    double actualRedAvg = 0.0;
};

EvalMetrics evaluatePowerTable(const std::vector<MatchSample>& samples,
                               size_t startIdx,
                               size_t endIdx,
                               const CharacterPowerTable& table) {
    EvalMetrics m{};
    const size_t n = (endIdx > startIdx) ? (endIdx - startIdx) : 0;
    if (n == 0) return m;

    double sumBrier = 0.0;
    double sumX = 0.0, sumY = 0.0, sumXX = 0.0, sumYY = 0.0, sumXY = 0.0;
    double sumProb = 0.0;

    OddsCalculator calc;
    for (size_t i = startIdx; i < endIdx; ++i) {
        const auto& s = samples[i];
        calc.calculate(s.red, s.blue, &table);
        const double pRed = calc.impliedRedWinProb();
        const double y    = s.actualRedOutcome;
        const double x    = static_cast<double>(calc.redPower() - calc.bluePower());

        const double err = pRed - y;
        sumBrier += err * err;
        sumProb  += pRed;
        sumX     += x;
        sumY     += y;
        sumXX    += x * x;
        sumYY    += y * y;
        sumXY    += x * y;
    }

    const double dn = static_cast<double>(n);
    m.brierScore   = sumBrier / dn;
    m.avgRedProb   = sumProb / dn;
    m.actualRedAvg = sumY / dn;

    const double cov  = sumXY - (sumX * sumY) / dn;
    const double varX = sumXX - (sumX * sumX) / dn;
    const double varY = sumYY - (sumY * sumY) / dn;
    if (varX > 1e-12 && varY > 1e-12) {
        m.pearsonR = cov / std::sqrt(varX * varY);
    }
    return m;
}

} // namespace

int main(int argc, char** argv) {
    Logger::instance().setLevel(LogLevel::Error);

    // Release 下默认跑满 1000 局校准；Debug/ASan 默认 200 局（可用 --games 覆盖）
#if defined(_DEBUG) || defined(PIG_CRT_LEAK_CHECK)
    int numGames = 200;
#else
    int numGames = 1000;
#endif
    bool verbose = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--games" && i + 1 < argc) numGames = std::max(40, std::stoi(argv[++i]));
        else if (arg == "--verbose") verbose = true;
    }

    pig_test::LeakGuard leakGuard;
    {
    std::vector<MatchSample> samples;
    samples.reserve(static_cast<size_t>(numGames));

    std::array<int, CHAR_COUNT> charGames{};
    std::array<double, CHAR_COUNT> charScoreSum{};
    int redWins = 0, blueWins = 0, draws = 0, aborts = 0;

    SearchBudget budget{};
    budget.deterministicMode = true;
    budget.maxMs = 0;

    GameEngine engine;
    engine.setDefaultPolicy(createAIPolicy(AIPolicyKind::TeamAlphaBeta, budget));

    // 使用与拟合集(800001..801000)完全隔离的独立验证种子(810001..811000)防止过拟合
    CharacterPicker picker;
    for (int g = 0; g < numGames; ++g) {
        const uint64_t seed = 810001ULL + static_cast<uint64_t>(g);
        std::mt19937_64 pickRng(deriveSubSeed(seed, kRngDomainBetSetup, 1));
        MatchSample s{};
        picker.pick(pickRng, s.red, s.blue);

        MatchConfig cfg{};
        cfg.matchId             = static_cast<uint64_t>(g + 1);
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
            cfg.fixedCharacters[i]     = s.red[i];
            cfg.fixedCharacters[i + 5] = s.blue[i];
        }

        engine.initMatch(cfg);
        while (!engine.isGameOver()) {
            engine.step();
        }

        const MatchResult& mr = engine.result();
        if (mr.termination == MatchTermination::AbortedByStepCap) {
            ++aborts;
            continue;
        }
        if (mr.isDraw) {
            s.actualRedOutcome = 0.5;
            ++draws;
        } else if (mr.winnerTeam == TeamId::Red) {
            s.actualRedOutcome = 1.0;
            ++redWins;
        } else {
            s.actualRedOutcome = 0.0;
            ++blueWins;
        }

        for (PigCharacter c : s.red) {
            charGames[c]++;
            charScoreSum[c] += s.actualRedOutcome;
        }
        for (PigCharacter c : s.blue) {
            charGames[c]++;
            charScoreSum[c] += (1.0 - s.actualRedOutcome);
        }
        samples.push_back(s);
    }

    PIG_CHECK(aborts == 0, "odds calibration matches must have zero step-cap aborts");
    PIG_CHECK(static_cast<int>(samples.size()) == numGames, "all calibration matches completed");

    const size_t split = samples.size() / 2;
    const auto legacyTable = CharacterPowerTable::legacyFormula();
    const auto calibTable  = CharacterPowerTable::calibrated();

    const EvalMetrics legacyAll  = evaluatePowerTable(samples, 0, samples.size(), legacyTable);
    const EvalMetrics legacyOos  = evaluatePowerTable(samples, split, samples.size(), legacyTable);
    const EvalMetrics calibAll   = evaluatePowerTable(samples, 0, samples.size(), calibTable);
    const EvalMetrics calibOos   = evaluatePowerTable(samples, split, samples.size(), calibTable);

    // 用前半样本拟合实测建议战力表（以 50% 胜率=5 分，每 ±5% 约 ±1.2 分线性映射并约束至 [1, 12]）
    std::array<int, CHAR_COUNT> trainGames{};
    std::array<double, CHAR_COUNT> trainScore{};
    for (size_t i = 0; i < split; ++i) {
        for (PigCharacter c : samples[i].red) {
            trainGames[c]++;
            trainScore[c] += samples[i].actualRedOutcome;
        }
        for (PigCharacter c : samples[i].blue) {
            trainGames[c]++;
            trainScore[c] += (1.0 - samples[i].actualRedOutcome);
        }
    }
    CharacterPowerTable fitted{};
    for (int c = 0; c < CHAR_COUNT; ++c) {
        const double wr = (trainGames[c] > 0) ? (trainScore[c] / trainGames[c]) : 0.5;
        const int sc = static_cast<int>(std::lround(5.0 + (wr - 0.5) * 24.0));
        fitted.score[c] = std::clamp(sc, 1, 12);
    }
    const EvalMetrics fittedOos = evaluatePowerTable(samples, split, samples.size(), fitted);

    PIG_CHECK(std::isfinite(legacyAll.brierScore) && legacyAll.brierScore > 0.0 && legacyAll.brierScore < 0.5,
              "legacy Brier score finite and reasonable");
    PIG_CHECK(std::isfinite(calibAll.brierScore) && calibAll.brierScore > 0.0 && calibAll.brierScore < 0.5,
              "calibrated Brier score finite and reasonable");
    PIG_CHECK(calibAll.brierScore < legacyAll.brierScore,
              "calibrated odds must strictly improve Brier Score over legacy formula on independent holdout");
    PIG_CHECK(calibAll.pearsonR > legacyAll.pearsonR,
              "calibrated odds must strictly improve Pearson r over legacy formula on independent holdout");

    if (verbose || numGames >= 1000) {
        std::cout << std::fixed << std::setprecision(4);
        std::cout << "=== 5v5 Odds Calibration Report (games=" << samples.size()
                  << ", R:" << redWins << " B:" << blueWins << " D:" << draws << ") ===\n";
        std::cout << "Legacy Formula   | Full Brier=" << legacyAll.brierScore
                  << " r=" << legacyAll.pearsonR
                  << " | OOS Brier=" << legacyOos.brierScore
                  << " r=" << legacyOos.pearsonR << "\n";
        std::cout << "Calibrated Table | Full Brier=" << calibAll.brierScore
                  << " r=" << calibAll.pearsonR
                  << " | OOS Brier=" << calibOos.brierScore
                  << " r=" << calibOos.pearsonR << "\n";
        std::cout << "Train->OOS Fit   | OOS Brier=" << fittedOos.brierScore
                  << " r=" << fittedOos.pearsonR << "\n";
        std::cout << "Character empirical win rates & power table:\n";
        for (int c = 0; c < CHAR_COUNT; ++c) {
            const double wr = (charGames[c] > 0) ? (charScoreSum[c] / charGames[c]) : 0.5;
            const int fullFit = std::clamp(static_cast<int>(std::lround(5.0 + (wr - 0.5) * 24.0)), 1, 12);
            std::cout << "  [" << std::setw(2) << c << "] " << charName(static_cast<PigCharacter>(c))
                      << " | games=" << charGames[c]
                      << " | wr=" << (wr * 100.0) << "%"
                      << " | legacy=" << legacyTable.score[c]
                      << " | calib=" << calibTable.score[c]
                      << " | empiricalFit=" << fullFit << "\n";
        }
    }

    // 离开作用域以释放 GameEngine 与 samples，随后做零泄漏核对
    }
    Logger::instance().clearRing();
    Logger::instance().configureFile("");

    const bool leakFree = leakGuard.verifyZeroLeaks();
    if (pig_test::failureCount() > 0 || !leakFree) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " calibration check(s) failed.\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount() << " odds calibration checks passed ("
              << numGames << " games, 0 leaks)\n";
    return 0;
}
