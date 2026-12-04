#include "settlement.h"
#include "characters.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

// ==================== 豆持久化 ====================
static std::string getCoinFilePath() {
#ifdef _WIN32
    // 保存在 exe 同目录
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string p(path);
    size_t last = p.find_last_of("\\/");
    if (last != std::string::npos) p = p.substr(0, last + 1);
    return p + "pigcoins.dat";
#else
    return "pigcoins.dat";
#endif
}

int SettlementManager::loadBalance() {
    std::string path = getCoinFilePath();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return defaultBalance();
    int balance = 0;
    if (fread(&balance, sizeof(int), 1, f) != 1) balance = defaultBalance();
    fclose(f);
    if (balance < 0) balance = defaultBalance();
    return balance;
}

void SettlementManager::saveBalance(int balance) {
    std::string path = getCoinFilePath();
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    fwrite(&balance, sizeof(int), 1, f);
    fclose(f);
}

// ==================== 结算 ====================
std::vector<SettleRecord> SettlementManager::settle(Team actualWinner,
                                                    const std::vector<BetRecord>& bets) {
    std::vector<SettleRecord> records;
    for (const auto& b : bets) {
        SettleRecord r;
        r.gamblerId = b.gamblerId;
        r.name      = b.name;
        r.betAmount = b.amount;
        r.betTeam   = b.team;
        r.betDraw   = b.betDraw;
        r.odds      = b.oddsAtBet;

        if (b.betDraw) {
            // 平局赔率只在真平局时赢
            r.won = false;  // 5v5 不可能平局（死了就没了）
            r.payout = 0;
        } else {
            r.won = (b.team == actualWinner);
            r.payout = r.won ? (int)(b.amount * b.oddsAtBet) : 0;
        }
        records.push_back(r);
    }
    return records;
}

// ==================== 趣味标题生成 ====================
BattleTitle SettlementManager::generateTitle(Team winner,
                                             const PigCharacter red[5], const PigCharacter blue[5],
                                             int roundNum, const std::vector<std::string>& battleLog) {
    (void)red;
    (void)blue;
    BattleTitle bt;

    const char* winnerName = (winner == TEAM_RED) ? "红队" : "蓝队";
    const char* loserName  = (winner == TEAM_RED) ? "蓝队" : "红队";

    // 分析战报日志找关键事件
    bool cuipiDied = false, yuqiuMissed = false;
    int killCount = 0, healCount = 0;
    std::string lastKiller;

    for (const auto& line : battleLog) {
        if (line.find("脆皮猪") != std::string::npos && line.find("阵亡") != std::string::npos)
            cuipiDied = true;
        if (line.find("羽球猪") != std::string::npos && line.find("下网") != std::string::npos)
            yuqiuMissed = true;
        if (line.find("受到") != std::string::npos && line.find("伤害") != std::string::npos)
            killCount++;
        if (line.find("回复") != std::string::npos)
            healCount++;
    }

    // 模板选择
    int tmpl = rand() % 6;

    if (cuipiDied && tmpl < 3) {
        bt.mainTitle = "脆皮猪一碰就碎，爆金币炸翻全场！";
        bt.subTitle = std::string(winnerName) + "笑纳大礼，" + loserName + "欲哭无泪";
    } else if (yuqiuMissed && tmpl < 3) {
        bt.mainTitle = "羽球猪全场扣杀0命中，下网次数创历史新高";
        bt.subTitle = std::string(winnerName) + "轻松拿下，" + loserName + "遗憾退场";
    } else if (roundNum <= 5) {
        bt.mainTitle = std::string(winnerName) + "闪电战！光速打卡下班";
        bt.subTitle = "仅用" + std::to_string(roundNum) + "轮就结束战斗，实力碾压";
    } else if (roundNum >= 15) {
        bt.mainTitle = "鏖战" + std::to_string(roundNum) + "轮！" + std::string(winnerName) + "艰难取胜";
        bt.subTitle = "双方拼至最后一兵一卒，堪称经典";
    } else if (killCount > 20) {
        bt.mainTitle = "血腥屠杀！全场" + std::to_string(killCount) + "次伤害记录";
        bt.subTitle = std::string(winnerName) + "火力全开，" + loserName + "难以招架";
    } else {
        bt.mainTitle = std::string(winnerName) + "稳扎稳打，拿下胜利";
        bt.subTitle = std::string(loserName) + "尽力了，下次再来";
    }

    // MVP 猜测
    bt.mvpName = pickMvp(battleLog);

    return bt;
}

std::string SettlementManager::pickMvp(const std::vector<std::string>& log) {
    // 简单启发式：统计每个角色名字出现的次数（活跃度）
    const char* chars[] = {"脆皮猪","舔芋猪","期末猪","导员猪","羽球猪",
                           "轻重猪","嘉豪猪","嘉欣猪","困困猪","饿饿猪",
                           "早八猪","打工猪"};
    int scores[12] = {0};

    for (const auto& line : log) {
        for (int i = 0; i < 12; i++) {
            if (line.find(chars[i]) != std::string::npos) {
                // 伤害+3 回复+2 出杀+1 死亡-5
                if (line.find("伤害") != std::string::npos) scores[i] += 3;
                else if (line.find("回复") != std::string::npos || line.find("桃") != std::string::npos) scores[i] += 2;
                else if (line.find("阵亡") != std::string::npos) scores[i] -= 5;
                else scores[i] += 1;
            }
        }
    }

    int best = 0, bestIdx = 0;
    for (int i = 0; i < 12; i++) {
        if (scores[i] > best) { best = scores[i]; bestIdx = i; }
    }
    return chars[bestIdx];
}

// ==================== 胜率统计持久化 ====================
static std::string getStatsPath() {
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

static void resetStats(int wins[CHAR_STAT_COUNT], int games[CHAR_STAT_COUNT], int surv[CHAR_STAT_COUNT], int kills[CHAR_STAT_COUNT],
                       int dmg[CHAR_STAT_COUNT], int rnds[CHAR_STAT_COUNT], int cards[CHAR_STAT_COUNT],
                       int& redW, int& blueW, int& total) {
    memset(wins, 0, CHAR_STAT_COUNT*sizeof(int)); memset(games, 0, CHAR_STAT_COUNT*sizeof(int));
    memset(surv, 0, CHAR_STAT_COUNT*sizeof(int)); memset(kills, 0, CHAR_STAT_COUNT*sizeof(int));
    memset(dmg, 0, CHAR_STAT_COUNT*sizeof(int));  memset(rnds, 0, CHAR_STAT_COUNT*sizeof(int));
    memset(cards, 0, CHAR_STAT_COUNT*sizeof(int));
    redW = 0; blueW = 0; total = 0;
}

static bool statsAreSane(const int wins[CHAR_STAT_COUNT], const int games[CHAR_STAT_COUNT], const int surv[CHAR_STAT_COUNT],
                         const int kills[CHAR_STAT_COUNT], const int dmg[CHAR_STAT_COUNT], const int rnds[CHAR_STAT_COUNT],
                         const int cards[CHAR_STAT_COUNT], int redW, int blueW, int total) {
    if (redW < 0 || blueW < 0 || total < 0 || redW + blueW != total) {
        return false;
    }

    for (int i = 0; i < CHAR_STAT_COUNT; ++i) {
        if (wins[i] < 0 || games[i] < 0 || surv[i] < 0 || kills[i] < 0 ||
            dmg[i] < 0 || rnds[i] < 0 || cards[i] < 0) {
            return false;
        }
        if (wins[i] > games[i] || surv[i] > games[i]) {
            return false;
        }
    }
    return true;
}

void SettlementManager::loadStats(int wins[CHAR_STAT_COUNT], int games[CHAR_STAT_COUNT], int surv[CHAR_STAT_COUNT], int kills[CHAR_STAT_COUNT],
                                   int dmg[CHAR_STAT_COUNT], int rnds[CHAR_STAT_COUNT], int cards[CHAR_STAT_COUNT],
                                   int& redW, int& blueW, int& total) {
    std::string path = getStatsPath();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        resetStats(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total);
        return;
    }
    int savedVer = 0;
    if (fread(&savedVer, sizeof(int), 1, f) != 1) {
        fclose(f);
        resetStats(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total);
        return;
    }
    if (savedVer != BALANCE_VERSION) {
        fclose(f);
        resetStats(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total);
        return;
    }
    bool ok = true;
    ok = ok && fread(wins, sizeof(int), CHAR_STAT_COUNT, f) == CHAR_STAT_COUNT;
    ok = ok && fread(games, sizeof(int), CHAR_STAT_COUNT, f) == CHAR_STAT_COUNT;
    ok = ok && fread(surv, sizeof(int), CHAR_STAT_COUNT, f) == CHAR_STAT_COUNT;
    ok = ok && fread(kills, sizeof(int), CHAR_STAT_COUNT, f) == CHAR_STAT_COUNT;
    ok = ok && fread(dmg, sizeof(int), CHAR_STAT_COUNT, f) == CHAR_STAT_COUNT;
    ok = ok && fread(rnds, sizeof(int), CHAR_STAT_COUNT, f) == CHAR_STAT_COUNT;
    ok = ok && fread(cards, sizeof(int), CHAR_STAT_COUNT, f) == CHAR_STAT_COUNT;
    ok = ok && fread(&redW, sizeof(int), 1, f) == 1;
    ok = ok && fread(&blueW, sizeof(int), 1, f) == 1;
    ok = ok && fread(&total, sizeof(int), 1, f) == 1;
    fclose(f);
    if (!ok || !statsAreSane(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total))
        resetStats(wins, games, surv, kills, dmg, rnds, cards, redW, blueW, total);
}

void SettlementManager::saveStats(const int wins[CHAR_STAT_COUNT], const int games[CHAR_STAT_COUNT], const int surv[CHAR_STAT_COUNT],
                                   const int kills[CHAR_STAT_COUNT], const int dmg[CHAR_STAT_COUNT], const int rnds[CHAR_STAT_COUNT],
                                   const int cards[CHAR_STAT_COUNT], int redW, int blueW, int total) {
    std::string path = getStatsPath();
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    int ver = BALANCE_VERSION;
    fwrite(&ver, sizeof(int), 1, f);
    fwrite(wins, sizeof(int), CHAR_STAT_COUNT, f);
    fwrite(games, sizeof(int), CHAR_STAT_COUNT, f);
    fwrite(surv, sizeof(int), CHAR_STAT_COUNT, f);
    fwrite(kills, sizeof(int), CHAR_STAT_COUNT, f);
    fwrite(dmg, sizeof(int), CHAR_STAT_COUNT, f);
    fwrite(rnds, sizeof(int), CHAR_STAT_COUNT, f);
    fwrite(cards, sizeof(int), CHAR_STAT_COUNT, f);
    fwrite(&redW, sizeof(int), 1, f);
    fwrite(&blueW, sizeof(int), 1, f);
    fwrite(&total, sizeof(int), 1, f);
    fclose(f);
}

void SettlementManager::updateStats(int wins[CHAR_STAT_COUNT], int games[CHAR_STAT_COUNT], int surv[CHAR_STAT_COUNT], int kills[CHAR_STAT_COUNT],
                                     int dmg[CHAR_STAT_COUNT], int rnds[CHAR_STAT_COUNT], int cards[CHAR_STAT_COUNT],
                                     int& redW, int& blueW, int& total,
                                     Team winner, const PigCharacter red[5], const PigCharacter blue[5],
                                     const Player* players) {
    total++;
    if (winner == TEAM_RED) redW++;
    else blueW++;

    // 红队 players[0..4]
    for (int i = 0; i < 5; i++) {
        int idx = (int)red[i] - 1;
        if (idx >= 0 && idx < CHAR_STAT_COUNT) {
            games[idx]++;
            if (winner == TEAM_RED) {
                wins[idx]++;
            }
            if (players[i].alive) surv[idx]++;
            kills[idx] += players[i].accumKills;
            dmg[idx]   += players[i].accumDamage;
            rnds[idx]  += players[i].accumRounds;
            cards[idx] += players[i].accumCards;
        }
    }
    // 蓝队 players[5..9]
    for (int i = 0; i < 5; i++) {
        int idx = (int)blue[i] - 1;
        if (idx >= 0 && idx < CHAR_STAT_COUNT) {
            games[idx]++;
            if (winner == TEAM_BLUE) {
                wins[idx]++;
            }
            if (players[5 + i].alive) surv[idx]++;
            kills[idx] += players[5 + i].accumKills;
            dmg[idx]   += players[5 + i].accumDamage;
            rnds[idx]  += players[5 + i].accumRounds;
            cards[idx] += players[5 + i].accumCards;
        }
    }
}
