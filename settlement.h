#pragma once
#include <string>
#include <vector>
#include "betting_round.h"

// ==================== 结算记录 ====================
struct SettleRecord {
    int  gamblerId;
    std::string name;
    int  betAmount;
    Team betTeam;
    bool betDraw;
    double odds;
    int  payout;       // 0 = 输了, >0 = 赢了的派彩
    bool won;
};

// ==================== 战报标题 ====================
struct BattleTitle {
    std::string mainTitle;   // 主标题
    std::string subTitle;    // 副标题
    std::string mvpName;     // MVP角色名
};

// ==================== 结算管理器 ====================
class SettlementManager {
public:
    // 结算：传入战斗结果和所有投注，返回每个人的结算记录
    std::vector<SettleRecord> settle(Team actualWinner, const std::vector<BetRecord>& bets);

    // 豆持久化
    static int  loadBalance();              // 读取余额，文件不存在返回10000
    static void saveBalance(int balance);   // 保存余额
    static int  defaultBalance() { return 10000; }

    // 趣味战报标题生成
    BattleTitle generateTitle(Team winner, const PigCharacter red[5], const PigCharacter blue[5],
                              int roundNum, const std::vector<std::string>& battleLog);

    // 胜率统计（扩展版）
    static void loadStats(int wins[13], int games[13], int surv[13], int kills[13],
                          int dmg[13], int rnds[13], int cards[13],
                          int& redW, int& blueW, int& total);
    static void saveStats(const int wins[13], const int games[13], const int surv[13],
                          const int kills[13], const int dmg[13], const int rnds[13],
                          const int cards[13], int redW, int blueW, int total);
    static void updateStats(int wins[13], int games[13], int surv[13], int kills[13],
                            int dmg[13], int rnds[13], int cards[13],
                            int& redW, int& blueW, int& total,
                            Team winner, const PigCharacter red[5], const PigCharacter blue[5],
                            const Player* players);

private:
    std::string pickMvp(const std::vector<std::string>& log);
};
