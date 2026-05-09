#pragma once
#include <vector>
#include <string>
#include "characters.h"
#include "team_battle.h"
#include "betting_system.h"

// ==================== AI 赌徒类型 ====================
enum GamblerType : unsigned char {
    GAMBLER_NORMAL = 0,
    GAMBLER_XUEBA,      // 1-学霸
    GAMBLER_XUEZHA,     // 2-学渣
    GAMBLER_HR,         // 3-资深HR
    GAMBLER_SUGUAN,     // 4-宿管大叔
    GAMBLER_FUDAO,      // 5-辅导员
    GAMBLER_MOYU,       // 6-摸鱼学大师
    GAMBLER_LEZIREN,    // 7-乐子人
    GAMBLER_PANGUAN,    // 8-赛博判官
    GAMBLER_XUANXUE,    // 9-玄学博主
    GAMBLER_CUICUI,     // 10-脆脆鲨
    GAMBLER_XIAOZU,     // 11-小组作业搭子
    GAMBLER_XUEZHANG,   // 12-毕业学长
    GAMBLER_COUNT = 12
};

// ==================== 投注记录 ====================
struct BetRecord {
    int  gamblerId;         // 0=玩家, 1-12=特殊赌徒, 13+=普通赌徒
    GamblerType type;
    Team team;              // TEAM_RED / TEAM_BLUE / draw (TEAM_RED=红胜 TEAM_BLUE=蓝胜)
    bool betDraw;
    int  amount;
    double oddsAtBet;       // 下注时刻赔率
    std::string danmaku;    // 弹幕文字
    std::string name;
};

// ==================== 弹幕消息 ====================
struct DanmakuMsg {
    double timestamp;       // 0.0-50.0 秒
    std::string text;
    int  gamblerId;
};

// ==================== 下注回合管理器 ====================
class BettingRound {
public:
    BettingRound();

    // 初始化：传入红蓝队阵容
    void startRound(const PigCharacter red[5], const PigCharacter blue[5]);

    // 推进时间轴：传入当前秒数(0~50)，返回本时段产生的弹幕和投注
    // 调用方反复调用 tick(t) 来推进，t 从 0 递增到 50
    // 返回 true 表示还有更多事件待处理
    bool tick(double elapsedSec,
              /*out*/ std::vector<DanmakuMsg>& danmaku,
              /*out*/ std::vector<BetRecord>&  newBets);

    // 玩家下注
    void playerBet(Team team, bool betDraw, int amount, /*out*/ double& lockedOdds);

    // 查询
    const OddsCalculator& odds() const { return m_odds; }
    const std::vector<BetRecord>& allBets() const { return m_bets; }
    int  playerBalance() const { return m_playerBalance; }
    int  totalRedBets()  const;
    int  totalBlueBets() const;
    bool isFinished()    const { return m_finished; }
    double elapsed()     const { return m_elapsed; }

private:
    void initGamblers();
    void shuffleGamblerOrder();
    BetRecord makeNormalBet(int id);
    BetRecord makeSpecialBet(int id, GamblerType type);

    // 12 个特殊赌徒决策
    BetRecord betXueba(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betXuezha(int id);
    BetRecord betHR(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betSuguan(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betFudao(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betMoyu(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betLeziren(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betPanguan(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betXuanxue(int id, double elapsedSec);
    BetRecord betCuicui(int id, const PigCharacter red[5], const PigCharacter blue[5]);
    BetRecord betXiaozu(int id);
    BetRecord betXuezhang(int id, const PigCharacter red[5], const PigCharacter blue[5]);

    // 战力评估（给普通赌徒用）
    double quickPower(const PigCharacter team[5]);

    // 状态
    PigCharacter m_redTeam[5];
    PigCharacter m_blueTeam[5];
    OddsCalculator m_odds;
    std::vector<BetRecord> m_bets;
    std::vector<int> m_gamblerOrder;   // 赌徒出场顺序
    int  m_nextGambler = 0;            // 下一个待出场的赌徒索引
    int  m_nextNormalId = 100;         // 普通赌徒编号
    int  m_specialCount = 0;          // 本局特殊赌徒数量(<=12)
    double m_nextGamblerTime = 0;     // 下一个赌徒出场时间
    double m_elapsed = 0;
    bool  m_finished = false;
    int   m_playerBalance = 10000;
    bool  m_playerBetYet = false;

    // 弹幕累积
    std::vector<DanmakuMsg> m_allDanmaku;
};
