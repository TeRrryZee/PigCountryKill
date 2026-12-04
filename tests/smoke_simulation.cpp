#include "../app_state.h"
#include "../settlement.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>

AppState* g_app = nullptr;

namespace {

int failures = 0;
constexpr int kMaxFailureDetails = 40;

std::string actionTypeName(ActionInfo::Type type) {
    switch (type) {
        case ActionInfo::NONE: return "NONE";
        case ActionInfo::DRAW: return "DRAW";
        case ActionInfo::HEAL: return "HEAL";
        case ActionInfo::EQUIP: return "EQUIP";
        case ActionInfo::KILL: return "KILL";
        case ActionInfo::DODGE: return "DODGE";
        case ActionInfo::DUEL: return "DUEL";
        case ActionInfo::AREA_SPELL: return "AREA_SPELL";
        case ActionInfo::WUXIE: return "WUXIE";
        case ActionInfo::DAMAGE: return "DAMAGE";
        case ActionInfo::DIE: return "DIE";
        case ActionInfo::DISMANTLE: return "DISMANTLE";
        case ActionInfo::STEAL: return "STEAL";
        case ActionInfo::GARDEN: return "GARDEN";
        case ActionInfo::DELAYED: return "DELAYED";
        case ActionInfo::TURN_START: return "TURN_START";
        case ActionInfo::TURN_END: return "TURN_END";
    }
    return "UNKNOWN";
}

std::string describeAction(const ActionInfo& action) {
    std::ostringstream out;
    out << " action=" << actionTypeName(action.type)
        << " from=" << action.from
        << " to=" << action.to
        << " card=" << (int)action.card
        << " msg=" << action.msg;
    return out.str();
}

std::string describeClassicState(const GameEngine& engine) {
    std::ostringstream out;
    out << " current=" << engine.currentPlayer()
        << " phase=" << (int)engine.currentPhase()
        << " pile=" << engine.cardPileSize()
        << " discard=" << engine.discardPileSize();
    for (int i = 1; i <= engine.playerCount(); ++i) {
        const Player& p = engine.player(i);
        out << " p" << i << "{alive=" << p.alive
            << ",id=" << p.identity
            << ",hp=" << p.hp
            << ",hand=" << p.hand.size()
            << ",rounds=" << p.accumRounds
            << "}";
    }
    return out.str();
}

void check(bool condition, const std::string& message) {
    if (!condition) {
        if (failures < kMaxFailureDetails) {
            std::cerr << "FAIL: " << message << "\n";
        } else if (failures == kMaxFailureDetails) {
            std::cerr << "FAIL: further smoke failures suppressed\n";
        }
        failures++;
    }
}

bool isHostileTargetAction(ActionInfo::Type type) {
    return type == ActionInfo::KILL ||
           type == ActionInfo::DUEL ||
           type == ActionInfo::DISMANTLE ||
           type == ActionInfo::STEAL ||
           type == ActionInfo::DELAYED;
}

std::string testStatsPath() {
#ifdef _WIN32
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string p(path);
    size_t last = p.find_last_of("\\/");
    if (last != std::string::npos) p = p.substr(0, last + 1);
    return p + "stats.dat";
#else
    return "stats.dat";
#endif
}

void fillStats(int value,
               int wins[CHAR_STAT_COUNT], int games[CHAR_STAT_COUNT], int surv[CHAR_STAT_COUNT],
               int kills[CHAR_STAT_COUNT], int dmg[CHAR_STAT_COUNT], int rnds[CHAR_STAT_COUNT],
               int cards[CHAR_STAT_COUNT]) {
    for (int i = 0; i < CHAR_STAT_COUNT; ++i) {
        wins[i] = games[i] = surv[i] = kills[i] = dmg[i] = rnds[i] = cards[i] = value;
    }
}

bool allStatsEqual(int value,
                   const int wins[CHAR_STAT_COUNT], const int games[CHAR_STAT_COUNT], const int surv[CHAR_STAT_COUNT],
                   const int kills[CHAR_STAT_COUNT], const int dmg[CHAR_STAT_COUNT], const int rnds[CHAR_STAT_COUNT],
                   const int cards[CHAR_STAT_COUNT]) {
    for (int i = 0; i < CHAR_STAT_COUNT; ++i) {
        if (wins[i] != value || games[i] != value || surv[i] != value ||
            kills[i] != value || dmg[i] != value || rnds[i] != value || cards[i] != value)
            return false;
    }
    return true;
}

int charStatIndex(PigCharacter c) {
    return static_cast<int>(c) - 1;
}

void runClassicSmoke() {
    AppState app;
    g_app = &app;
    app.devMode = true;
    app.mode = MODE_CLASSIC;

    std::srand(20260518);
    for (int game = 0; game < 5; ++game) {
        app.engine.initRandom();
        check(app.engine.countAllCards() == DECK_SIZE,
              "classic game " + std::to_string(game) + " starts with complete deck, total=" +
              std::to_string(app.engine.countAllCards()));
        std::string cardError;
        check(app.engine.validateCardOwnership(&cardError),
              "classic game " + std::to_string(game) + " starts with valid card ownership: " + cardError);

        int steps = 0;
        while (!app.engine.isGameOver() && steps < 30000) {
            ActionInfo action = app.engine.step();
            check(app.engine.countAllCards() == DECK_SIZE,
                  "classic game " + std::to_string(game) + " step " + std::to_string(steps) +
                  " preserves total card count, total=" + std::to_string(app.engine.countAllCards()) +
                  describeAction(action));
            cardError.clear();
            check(app.engine.validateCardOwnership(&cardError),
                  "classic game " + std::to_string(game) + " step " + std::to_string(steps) +
                  " keeps valid card ownership: " + cardError + describeAction(action));
            ++steps;
        }

        check(app.engine.isGameOver(),
              "classic game reaches game over before step limit, game=" + std::to_string(game) +
              describeClassicState(app.engine));
    }
}

void runTeamBattleSmoke() {
    AppState app;
    g_app = &app;
    app.devMode = true;
    app.mode = MODE_TEAM_BATTLE;

    std::srand(20260518);
    for (int game = 0; game < 20; ++game) {
        CharacterPicker picker;
        PigCharacter red[5], blue[5], chars[10];
        picker.pick(red, blue);
        for (int i = 0; i < 5; ++i) {
            chars[i] = red[i];
            chars[i + 5] = blue[i];
        }

        app.teamBattle.initBattle(chars);
        check(app.teamBattle.countAllCards() == DECK_SIZE,
              "team battle " + std::to_string(game) + " starts with complete deck, total=" +
              std::to_string(app.teamBattle.countAllCards()));
        std::string cardError;
        check(app.teamBattle.validateCardOwnership(&cardError),
              "team battle " + std::to_string(game) + " starts with valid card ownership: " + cardError);

        std::string slotError;
        check(app.teamBattle.validateSlots(&slotError), "team battle starts with valid slots: " + slotError);

        int steps = 0;
        while (!app.teamBattle.isGameOver() && steps < 50000) {
            ActionInfo action = app.teamBattle.step();

            if (isHostileTargetAction(action.type) && action.from > 0 && action.to > 0 && action.from != action.to) {
                check(app.teamBattle.playerTeam(action.from) != app.teamBattle.playerTeam(action.to),
                      "team battle hostile action targets enemy team, game=" + std::to_string(game) +
                      " step=" + std::to_string(steps) + describeAction(action));
            }

            slotError.clear();
            check(app.teamBattle.validateSlots(&slotError), "team battle keeps valid slots: " + slotError);
            check(app.teamBattle.countAllCards() == DECK_SIZE,
                  "team battle " + std::to_string(game) + " step " + std::to_string(steps) +
                  " preserves total card count, total=" + std::to_string(app.teamBattle.countAllCards()) +
                  describeAction(action));
            cardError.clear();
            check(app.teamBattle.validateCardOwnership(&cardError),
                  "team battle " + std::to_string(game) + " step " + std::to_string(steps) +
                  " keeps valid card ownership: " + cardError + describeAction(action));
            ++steps;
        }

        check(app.teamBattle.isGameOver(), "team battle reaches game over before step limit");
    }
}

void runSettlementStatsTests() {
    const std::string path = testStatsPath();
    std::remove(path.c_str());

    int wins[CHAR_STAT_COUNT], games[CHAR_STAT_COUNT], surv[CHAR_STAT_COUNT];
    int kills[CHAR_STAT_COUNT], dmg[CHAR_STAT_COUNT], rnds[CHAR_STAT_COUNT], cards[CHAR_STAT_COUNT];
    int redW = 0, blueW = 0, total = 0;

    fillStats(0, wins, games, surv, kills, dmg, rnds, cards);
    wins[0] = 3; games[0] = 5; surv[0] = 2; kills[0] = 4; dmg[0] = 8; rnds[0] = 11; cards[0] = 13;
    SettlementManager::saveStats(wins, games, surv, kills, dmg, rnds, cards, 7, 9, 16);

    fillStats(-1, wins, games, surv, kills, dmg, rnds, cards);
    redW = blueW = total = -1;
    SettlementManager::loadStats(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total);
    check(wins[0] == 3 && games[0] == 5 && surv[0] == 2 && kills[0] == 4 &&
          dmg[0] == 8 && rnds[0] == 11 && cards[0] == 13 &&
          redW == 7 && blueW == 9 && total == 16,
          "settlement stats round-trip preserves saved counters");

    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        int version = BALANCE_VERSION;
        int partial = 12345;
        out.write(reinterpret_cast<const char*>(&version), sizeof(version));
        out.write(reinterpret_cast<const char*>(&partial), sizeof(partial));
    }

    fillStats(99, wins, games, surv, kills, dmg, rnds, cards);
    redW = blueW = total = 99;
    SettlementManager::loadStats(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total);
    check(allStatsEqual(0, wins, games, surv, kills, dmg, rnds, cards) &&
          redW == 0 && blueW == 0 && total == 0,
          "settlement stats resets truncated stats.dat instead of keeping stale values");

    fillStats(0, wins, games, surv, kills, dmg, rnds, cards);
    wins[0] = -5;
    games[0] = 1;
    SettlementManager::saveStats(wins, games, surv, kills, dmg, rnds, cards, 1, 1, 1);

    fillStats(77, wins, games, surv, kills, dmg, rnds, cards);
    redW = blueW = total = 77;
    SettlementManager::loadStats(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total);
    check(allStatsEqual(0, wins, games, surv, kills, dmg, rnds, cards) &&
          redW == 0 && blueW == 0 && total == 0,
          "settlement stats resets negative or inconsistent counters");

    std::remove(path.c_str());
}

void runUpdateStatsTests() {
    int wins[CHAR_STAT_COUNT], games[CHAR_STAT_COUNT], surv[CHAR_STAT_COUNT];
    int kills[CHAR_STAT_COUNT], dmg[CHAR_STAT_COUNT], rnds[CHAR_STAT_COUNT], cards[CHAR_STAT_COUNT];
    int redW = 0, blueW = 0, total = 0;
    fillStats(0, wins, games, surv, kills, dmg, rnds, cards);

    PigCharacter red[5] = {CHAR_CUIPI, CHAR_TIANYU, CHAR_QIMO, CHAR_DAOYUAN, CHAR_YUQIU};
    PigCharacter blue[5] = {CHAR_QINGZHONG, CHAR_JIAHAO, CHAR_JIAXIN, CHAR_KUNKUN, CHAR_EE};
    Player players[10];
    for (int i = 0; i < 10; ++i) {
        players[i].alive = false;
        players[i].accumKills = i + 1;
        players[i].accumDamage = (i + 1) * 2;
        players[i].accumRounds = (i + 1) * 3;
        players[i].accumCards = (i + 1) * 4;
    }
    players[0].alive = true;
    players[5].alive = true;

    SettlementManager::updateStats(wins, games, surv, kills, dmg, rnds, cards,
                                   redW, blueW, total, TEAM_RED, red, blue, players);

    const int redIdx = charStatIndex(CHAR_CUIPI);
    const int blueIdx = charStatIndex(CHAR_QINGZHONG);
    check(total == 1 && redW == 1 && blueW == 0,
          "updateStats increments game and winner totals");
    check(games[redIdx] == 1 && wins[redIdx] == 1 && surv[redIdx] == 1 &&
          kills[redIdx] == 1 && dmg[redIdx] == 2 && rnds[redIdx] == 3 && cards[redIdx] == 4,
          "updateStats records winning character counters");
    check(games[blueIdx] == 1 && wins[blueIdx] == 0 && surv[blueIdx] == 1 &&
          kills[blueIdx] == 6 && dmg[blueIdx] == 12 && rnds[blueIdx] == 18 && cards[blueIdx] == 24,
          "updateStats counts surviving losing characters in survival rate");
}

} // namespace

int main() {
    runClassicSmoke();
    runTeamBattleSmoke();
    runSettlementStatsTests();
    runUpdateStatsTests();

    if (failures != 0) {
        std::cerr << failures << " smoke checks failed\n";
        return 1;
    }

    std::cout << "PASS: smoke simulation checks passed\n";
    return 0;
}
