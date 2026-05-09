#include "betting_round.h"
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <ctime>

// ==================== 工具 ====================
static int randAmount() { return 2000 + rand() % 3001; }  // 2000-5000
static Team randTeam()  { return (rand() % 2) ? TEAM_BLUE : TEAM_RED; }
static Team oppTeam(Team t) { return (t == TEAM_RED) ? TEAM_BLUE : TEAM_RED; }

static bool hasChar(const PigCharacter team[5], PigCharacter c) {
    for (int i = 0; i < 5; i++) if (team[i] == c) return true;
    return false;
}

// ==================== BettingRound ====================
BettingRound::BettingRound() { srand((unsigned)time(0)); }

void BettingRound::startRound(const PigCharacter red[5], const PigCharacter blue[5]) {
    for (int i = 0; i < 5; i++) { m_redTeam[i] = red[i]; m_blueTeam[i] = blue[i]; }
    m_odds.calculate(red, blue);
    m_bets.clear();
    m_allDanmaku.clear();
    m_elapsed = 0;
    m_finished = false;
    m_playerBetYet = false;

    // 随机决定特殊赌徒数量（5-12个），其余补普通赌徒到12人
    m_specialCount = 5 + rand() % 8;  // 5-12
    initGamblers();
}

void BettingRound::initGamblers() {
    // 前 m_specialCount 个是特殊赌徒，后面补普通赌徒到12人
    m_gamblerOrder.clear();
    for (int i = 0; i < m_specialCount; i++)
        m_gamblerOrder.push_back(i);   // 0=学霸,1=学渣,...按 GamblerType 顺序

    // 补充普通赌徒
    int normalCount = 12 - m_specialCount;
    for (int i = 0; i < normalCount; i++)
        m_gamblerOrder.push_back(-1);  // -1 表示普通赌徒

    // 随机打乱出场顺序
    for (int i = 0; i < (int)m_gamblerOrder.size(); i++) {
        int j = rand() % m_gamblerOrder.size();
        std::swap(m_gamblerOrder[i], m_gamblerOrder[j]);
    }

    m_nextGambler = 0;
    m_nextGamblerTime = 1.0 + (rand() % 200) / 100.0;  // 1-3秒第一个出场
}

double BettingRound::quickPower(const PigCharacter team[5]) {
    double p = 0;
    for (int i = 0; i < 5; i++) p += charBaseHp(team[i]);
    return p;
}

bool BettingRound::tick(double elapsedSec,
                        std::vector<DanmakuMsg>& danmaku,
                        std::vector<BetRecord>& newBets) {
    if (m_finished) return false;
    m_elapsed = elapsedSec;
    danmaku.clear();
    newBets.clear();

    if (elapsedSec > 50.0) {
        m_finished = true;
        return false;
    }

    // 0-40秒：AI赌徒逐个出场
    if (elapsedSec <= 40.0 && m_nextGambler < (int)m_gamblerOrder.size()) {
        while (m_nextGambler < (int)m_gamblerOrder.size() && elapsedSec >= m_nextGamblerTime) {
            int gid = m_nextGambler + 1;  // 1-based ID
            int gtype = m_gamblerOrder[m_nextGambler];
            BetRecord bet;

            if (gtype < 0) {
                bet = makeNormalBet(gid);
            } else {
                GamblerType gt = (GamblerType)(gtype + 1);  // 0-based→1-based enum
                bet = makeSpecialBet(gid, gt);
            }

            m_bets.push_back(bet);
            newBets.push_back(bet);

            // 弹幕
            DanmakuMsg dm;
            dm.timestamp = elapsedSec;
            dm.text = bet.danmaku;
            dm.gamblerId = gid;
            danmaku.push_back(dm);
            m_allDanmaku.push_back(dm);

            // 更新赔率
            m_odds.updateOdds(totalRedBets(), totalBlueBets());

            m_nextGambler++;
            // 下一位3-5秒后出场
            m_nextGamblerTime = elapsedSec + 3.0 + (rand() % 200) / 100.0;
            if (m_nextGamblerTime > 40.0) m_nextGamblerTime = 40.0;
        }
    }

    return !m_finished;
}

void BettingRound::playerBet(Team team, bool betDraw, int amount, double& lockedOdds) {
    if (m_playerBetYet || amount > m_playerBalance || amount < 100) return;
    m_playerBetYet = true;
    m_playerBalance -= amount;

    BetRecord bet;
    bet.gamblerId = 0;
    bet.type = GAMBLER_NORMAL;
    bet.team = team;
    bet.betDraw = betDraw;
    bet.amount = amount;
    bet.oddsAtBet = betDraw ? m_odds.drawOdds() : (team == TEAM_RED ? m_odds.redOdds() : m_odds.blueOdds());
    bet.name = "玩家";
    bet.danmaku = "";
    m_bets.push_back(bet);
    lockedOdds = bet.oddsAtBet;

    m_odds.updateOdds(totalRedBets(), totalBlueBets());
}

int BettingRound::totalRedBets() const {
    int sum = 0;
    for (auto& b : m_bets) if (!b.betDraw && b.team == TEAM_RED) sum += b.amount;
    return sum;
}

int BettingRound::totalBlueBets() const {
    int sum = 0;
    for (auto& b : m_bets) if (!b.betDraw && b.team == TEAM_BLUE) sum += b.amount;
    return sum;
}

// ==================== 普通赌徒 ====================
BetRecord BettingRound::makeNormalBet(int id) {
    BetRecord b;
    b.gamblerId = id;
    b.type = GAMBLER_NORMAL;
    b.name = "路人" + std::to_string(id);
    b.amount = randAmount();
    b.betDraw = false;

    double rp = quickPower(m_redTeam);
    double bp = quickPower(m_blueTeam);
    // 15%随机浮动
    rp *= 0.85 + (rand() % 31) / 100.0;
    bp *= 0.85 + (rand() % 31) / 100.0;

    if (rp > bp) b.team = TEAM_RED;
    else if (bp > rp) b.team = TEAM_BLUE;
    else b.team = randTeam();

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();

    const char* side = (b.team == TEAM_RED) ? "红队" : "蓝队";
    b.danmaku = std::string("我觉得") + side + "赢面大，押" + std::to_string(b.amount) + "币";
    return b;
}

// ==================== 特殊赌徒 ====================
BetRecord BettingRound::makeSpecialBet(int id, GamblerType type) {
    switch (type) {
        case GAMBLER_XUEBA:    return betXueba(id, m_redTeam, m_blueTeam);
        case GAMBLER_XUEZHA:   return betXuezha(id);
        case GAMBLER_HR:       return betHR(id, m_redTeam, m_blueTeam);
        case GAMBLER_SUGUAN:   return betSuguan(id, m_redTeam, m_blueTeam);
        case GAMBLER_FUDAO:    return betFudao(id, m_redTeam, m_blueTeam);
        case GAMBLER_MOYU:     return betMoyu(id, m_redTeam, m_blueTeam);
        case GAMBLER_LEZIREN:  return betLeziren(id, m_redTeam, m_blueTeam);
        case GAMBLER_PANGUAN:  return betPanguan(id, m_redTeam, m_blueTeam);
        case GAMBLER_XUANXUE:  return betXuanxue(id, m_elapsed);
        case GAMBLER_CUICUI:   return betCuicui(id, m_redTeam, m_blueTeam);
        case GAMBLER_XIAOZU:   return betXiaozu(id);
        case GAMBLER_XUEZHANG: return betXuezhang(id, m_redTeam, m_blueTeam);
        default:               return makeNormalBet(id);
    }
}

// ---- 1. 学霸 ----
BetRecord BettingRound::betXueba(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_XUEBA; b.name = "学霸";
    b.amount = randAmount(); b.betDraw = false;

    auto score = [](const PigCharacter t[5]) {
        double s = 0;
        for (int i = 0; i < 5; i++) {
            s += charBaseHp(t[i]) * 3 + 2 * 2;  // 体力×3 + 技能数×2
            if (t[i] == CHAR_QIMO)  s += 10;     // 期末猪加分
            if (t[i] == CHAR_KUNKUN) s -= 5;      // 困困猪扣分
        }
        return s;
    };

    double rs = score(red), bs = score(blue);

    if (rs > bs) { b.team = TEAM_RED; b.danmaku = "我推演过了，红队期望胜率更高。"; }
    else if (bs > rs) { b.team = TEAM_BLUE; b.danmaku = "蓝队整体模型更优，数据不会说谎。"; }
    else { b.team = randTeam(); b.danmaku = "双方期望接近，但数据偏红。"; }

    // 极小概率押平局
    if (rand() % 20 == 0) { b.betDraw = true; b.team = TEAM_RED; b.danmaku = "小概率事件值得一搏，押平。"; }

    b.oddsAtBet = b.betDraw ? m_odds.drawOdds() : (b.team == TEAM_RED ? m_odds.redOdds() : m_odds.blueOdds());

    if (hasChar((b.team == TEAM_RED) ? blue : red, CHAR_QIMO))
        b.danmaku += " 注意，抱佛脚过牌是超模的。";
    if (hasChar((b.team != TEAM_RED) ? blue : red, CHAR_KUNKUN))
        b.danmaku += " 有困困猪的队后期缺防御牌。";

    return b;
}

// ---- 2. 学渣 ----
BetRecord BettingRound::betXuezha(int id) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_XUEZHA; b.name = "学渣";
    b.amount = randAmount(); b.betDraw = false;

    int lucky = 1 + rand() % 13;  // 今日幸运数字

    // 数名字笔画（用体力值代替）
    int redStrokes = 0, blueStrokes = 0;
    for (int i = 0; i < 5; i++) { redStrokes += charBaseHp(m_redTeam[i]); blueStrokes += charBaseHp(m_blueTeam[i]); }

    int r = redStrokes % lucky, bl = blueStrokes % lucky;

    if (r < bl) { b.team = TEAM_RED; b.danmaku = "红队笔画总和除以" + std::to_string(lucky) + "余数更小，必赢。"; }
    else if (bl < r) { b.team = TEAM_BLUE; b.danmaku = "蓝队笔画对" + std::to_string(lucky) + "取余更优，稳了。"; }
    else { b.team = randTeam(); b.danmaku = "余数相等，看直觉了。"; }

    // 30%概率在赔率>5时押平局
    if (m_odds.drawOdds() > 5.0 && rand() % 10 < 3) {
        b.betDraw = true;
        b.danmaku = "这把平局，直觉。";
    }

    b.oddsAtBet = b.betDraw ? m_odds.drawOdds() : (b.team == TEAM_RED ? m_odds.redOdds() : m_odds.blueOdds());
    return b;
}

// ---- 3. HR ----
BetRecord BettingRound::betHR(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_HR; b.name = "资深HR";
    b.amount = randAmount(); b.betDraw = false;

    if (hasChar(red, CHAR_DAGONG) && hasChar(blue, CHAR_DAGONG)) {
        b.team = (quickPower(red) > quickPower(blue)) ? TEAM_RED : TEAM_BLUE;
        b.danmaku = "两边都有打工猪，简历都筛了，看综合素质吧。";
    } else if (hasChar(red, CHAR_DAGONG)) {
        b.team = TEAM_BLUE; b.danmaku = "红队有打工猪？加班到猝死的简历直接筛掉。";
    } else if (hasChar(blue, CHAR_DAGONG)) {
        b.team = TEAM_RED; b.danmaku = "蓝队有打工猪，这简历我先筛了。";
    } else {
        b.team = (quickPower(red) > quickPower(blue)) ? TEAM_RED : TEAM_BLUE;
        b.danmaku = "综合评估，体力值更高的一方更稳定。";
    }

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    return b;
}

// ---- 4. 宿管大叔 ----
BetRecord BettingRound::betSuguan(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_SUGUAN; b.name = "宿管大叔";
    b.amount = randAmount(); b.betDraw = false;

    auto activeCount = [](const PigCharacter t[5]) {
        int n = 0;
        // 主动技能角色：舔芋(舔芋), 羽球(扣杀), 轻重(轻/重), 嘉欣(叫错了), 导员(请假条), 饿饿(干饭), 早八(闹钟)
        for (int i = 0; i < 5; i++) {
            if (t[i] == CHAR_TIANYU || t[i] == CHAR_YUQIU || t[i] == CHAR_QINGZHONG ||
                t[i] == CHAR_JIAXIN || t[i] == CHAR_DAOYUAN || t[i] == CHAR_EE || t[i] == CHAR_ZAOBA)
                n++;
        }
        return n;
    };

    int ra = activeCount(red), ba = activeCount(blue);

    if (ra > ba) { b.team = TEAM_BLUE; b.danmaku = "红队主动技能太多，花里胡哨的，到点熄灯！"; }
    else if (ba > ra) { b.team = TEAM_RED; b.danmaku = "蓝队技能多=熬夜打游戏，不稳。红队老实。"; }
    else {
        // 看困困猪
        if (hasChar(red, CHAR_KUNKUN)) { b.team = TEAM_RED; b.danmaku = "困困猪在红队，一看就作息规律。"; }
        else if (hasChar(blue, CHAR_KUNKUN)) { b.team = TEAM_BLUE; b.danmaku = "困困猪在蓝队，睡得早就是好。"; }
        else { b.team = randTeam(); b.danmaku = "都差不多，随便押。"; }
    }

    // 期末猪扣分
    if (hasChar((b.team == TEAM_RED) ? red : blue, CHAR_QIMO)) {
        b.team = oppTeam(b.team);
        b.danmaku = "期末猪临时抱佛脚，做不出好局，押对面。";
    }

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    return b;
}

// ---- 5. 辅导员 ----
BetRecord BettingRound::betFudao(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_FUDAO; b.name = "辅导员";
    b.amount = randAmount(); b.betDraw = false;

    // 有脆皮猪就押对面
    if (hasChar(red, CHAR_CUIPI)) { b.team = TEAM_BLUE; b.danmaku = "脆皮猪爆金币太吵了，影响班级和谐，押蓝队。"; }
    else if (hasChar(blue, CHAR_CUIPI)) { b.team = TEAM_RED; b.danmaku = "脆皮猪那个爆金币太危险了，押红队安全。"; }
    // 有导员猪押导员所在队
    else if (hasChar(red, CHAR_DAOYUAN)) { b.team = TEAM_RED; b.danmaku = "导员猪的请假条能稳住局势，我相信组织。"; }
    else if (hasChar(blue, CHAR_DAOYUAN)) { b.team = TEAM_BLUE; b.danmaku = "导员猪有组织纪律性，能控场。"; }
    else {
        b.team = (quickPower(red) > quickPower(blue)) ? TEAM_RED : TEAM_BLUE;
        b.danmaku = "求稳，押体力值高的。双方注意安全友谊第一。";
    }

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    return b;
}

// ---- 6. 摸鱼学大师 ----
BetRecord BettingRound::betMoyu(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_MOYU; b.name = "摸鱼学大师";
    b.amount = randAmount(); b.betDraw = false;

    if (hasChar(red, CHAR_DAGONG)) { b.team = TEAM_BLUE; b.danmaku = "打工是不可能打工的，红队有打工猪，押对面。"; }
    else if (hasChar(blue, CHAR_DAGONG)) { b.team = TEAM_RED; b.danmaku = "蓝队的打工猪会自己猝死，押红队躺赢。"; }
    else if (hasChar(red, CHAR_QINGZHONG)) { b.team = TEAM_RED; b.danmaku = "轻重猪在红队，能发能拆，抱大腿省心。"; }
    else if (hasChar(blue, CHAR_QINGZHONG)) { b.team = TEAM_BLUE; b.danmaku = "轻重猪一举手，输赢全看他。"; }
    else {
        int redBig = 0, blueBig = 0;
        for (int i = 0; i < 5; i++) {
            if (charBaseHp(red[i]) >= 4) redBig++;
            if (charBaseHp(blue[i]) >= 4) blueBig++;
        }
        b.team = (redBig > blueBig) ? TEAM_RED : TEAM_BLUE;
        b.danmaku = "这队操作要求少，牌多不用动脑。";
    }

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    return b;
}

// ---- 7. 乐子人 ----
BetRecord BettingRound::betLeziren(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_LEZIREN; b.name = "乐子人";
    b.amount = randAmount(); b.betDraw = false;

    // 有羽球猪就押
    if (hasChar(red, CHAR_YUQIU)) { b.team = TEAM_RED; b.danmaku = "有羽球猪！扣杀——哦下网了，哈哈哈哈！"; }
    else if (hasChar(blue, CHAR_YUQIU)) { b.team = TEAM_BLUE; b.danmaku = "羽球猪在蓝队！又菜又爱玩，看下网能笑一天。"; }
    // 脆皮猪在场就押对面并起哄
    else if (hasChar(red, CHAR_CUIPI)) { b.team = TEAM_BLUE; b.danmaku = "碰他！碰脆皮！我要看爆金币！"; }
    else if (hasChar(blue, CHAR_CUIPI)) { b.team = TEAM_RED; b.danmaku = "红队快打脆皮！爆金币全场最佳！"; }
    // 饿饿+舔芋同队
    else if (hasChar(red, CHAR_EE) && hasChar(red, CHAR_TIANYU)) { b.team = TEAM_RED; b.danmaku = "美食区UP主联动了！饿饿猪+舔芋猪，重注红队！"; }
    else if (hasChar(blue, CHAR_EE) && hasChar(blue, CHAR_TIANYU)) { b.team = TEAM_BLUE; b.danmaku = "蓝队美食组合！舔芋+干饭，节目效果拉满！"; }
    else { b.team = randTeam(); b.danmaku = "没乐子，随便押。这把看点不足啊。"; }

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    b.amount = randAmount() + 1000;  // 乐子人押更多
    return b;
}

// ---- 8. 赛博判官 ----
BetRecord BettingRound::betPanguan(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_PANGUAN; b.name = "赛博判官";
    b.amount = randAmount(); b.betDraw = false;

    auto moralScore = [](const PigCharacter t[5]) {
        int s = 0;
        for (int i = 0; i < 5; i++) {
            switch (t[i]) {
                case CHAR_TIANYU:  s += 8; break;   // 奶队友，道德分高
                case CHAR_DAOYUAN: s += 10; break;  // 官方背书
                case CHAR_DAGONG:  s += 5; break;   // 被迫加班，同情分
                case CHAR_CUIPI:   s -= 5; break;   // 爆金币前科
                case CHAR_YUQIU:   s += 3; break;   // 菜但努力
                case CHAR_QIMO:    s += 4; break;   // 努力学习
                default:           s += 5; break;
            }
        }
        return s;
    };

    int rs = moralScore(red), bs = moralScore(blue);
    if (rs > bs) { b.team = TEAM_RED; b.danmaku = "经审理，红队道德总分更高。本院宣判：红队胜诉。"; }
    else { b.team = TEAM_BLUE; b.danmaku = "蓝队道德指数占优，本院宣判：蓝队胜诉。"; }

    if (hasChar(red, CHAR_CUIPI)) b.danmaku += " 脆皮猪有爆金币前科，减刑……减分。";
    if (hasChar(red, CHAR_DAGONG)) b.danmaku += " 打工猪存在被迫加班情节，同情分+10。";

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    return b;
}

// ---- 9. 玄学博主 ----
BetRecord BettingRound::betXuanxue(int id, double elapsedSec) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_XUANXUE; b.name = "玄学博主";
    b.amount = randAmount(); b.betDraw = false;

    int sec = (int)elapsedSec % 60;
    int r = sec % 3;

    if (r == 0) {
        if (rand() % 3 == 0) { b.betDraw = true; b.team = TEAM_RED; b.danmaku = "宜守不宜攻，大师刚起卦，押平。"; }
        else { b.team = TEAM_RED; b.danmaku = "今日火象大旺，红属火，红队稳。"; }
    } else if (r == 1) {
        b.team = TEAM_BLUE; b.danmaku = "水逆退散，蓝属水，这把蓝队。";
    } else {
        if (rand() % 2 == 0) { b.betDraw = true; b.team = TEAM_RED; b.danmaku = "押平，懂的都懂，不懂别问。"; }
        else { b.team = (rand() % 2) ? TEAM_RED : TEAM_BLUE; b.danmaku = "水晶球显示这方赢，粉丝信我。"; }
    }

    b.oddsAtBet = b.betDraw ? m_odds.drawOdds() : (b.team == TEAM_RED ? m_odds.redOdds() : m_odds.blueOdds());
    return b;
}

// ---- 10. 脆脆鲨 ----
BetRecord BettingRound::betCuicui(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_CUICUI; b.name = "脆脆鲨";
    b.amount = randAmount(); b.betDraw = false;

    if (hasChar(red, CHAR_CUIPI)) { b.team = TEAM_BLUE; b.danmaku = "别选脆皮！别选脆皮！红队有脆皮，我押蓝队。"; }
    else if (hasChar(blue, CHAR_CUIPI)) { b.team = TEAM_RED; b.danmaku = "脆皮在蓝队，太吓人了，红队安全。"; }
    else {
        // 押奶妈多的队
        int redHeal = 0, blueHeal = 0;
        for (int i = 0; i < 5; i++) {
            if (red[i] == CHAR_TIANYU || red[i] == CHAR_DAOYUAN) redHeal++;
            if (blue[i] == CHAR_TIANYU || blue[i] == CHAR_DAOYUAN) blueHeal++;
        }
        if (redHeal > blueHeal) { b.team = TEAM_RED; b.danmaku = "脆皮不在，红队奶妈多，值得信赖。"; }
        else if (blueHeal > redHeal) { b.team = TEAM_BLUE; b.danmaku = "蓝队奶妈多，这把放心了。"; }
        else { b.team = (quickPower(red) > quickPower(blue)) ? TEAM_RED : TEAM_BLUE; b.danmaku = "没有脆皮，太幸福了，随便押。"; }
    }

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    return b;
}

// ---- 11. 小组作业搭子 ----
BetRecord BettingRound::betXiaozu(int id) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_XIAOZU; b.name = "小组作业搭子";
    b.amount = randAmount(); b.betDraw = false;

    // 观察已下注的赌徒，跟多数
    int redVotes = 0, blueVotes = 0, drawVotes = 0;
    for (auto& bet : m_bets) {
        if (bet.gamblerId == 0) continue;
        if (bet.betDraw) drawVotes++;
        else if (bet.team == TEAM_RED) redVotes++;
        else blueVotes++;
    }

    if (redVotes > blueVotes && redVotes > drawVotes) {
        b.team = TEAM_RED; b.danmaku = "大家都押红？跟他准没错。";
    } else if (blueVotes > redVotes && blueVotes > drawVotes) {
        b.team = TEAM_BLUE; b.danmaku = "多数人押蓝，随大流。";
    } else if (drawVotes > 0 && drawVotes >= redVotes && drawVotes >= blueVotes) {
        b.betDraw = true; b.danmaku = "这么多人押平？跟了。";
    } else {
        b.team = randTeam(); b.danmaku = "票数差不多……凭感觉吧。";
    }

    // 附和一个最响亮的声音
    for (auto& bet : m_bets) {
        if (bet.type == GAMBLER_XUEBA) { b.danmaku += " 学霸押这方，跟他没错。"; break; }
        if (bet.type == GAMBLER_HR) { b.danmaku += " HR眼光毒，职场人不会错。"; break; }
    }

    b.oddsAtBet = b.betDraw ? m_odds.drawOdds() : (b.team == TEAM_RED ? m_odds.redOdds() : m_odds.blueOdds());
    return b;
}

// ---- 12. 毕业学长 ----
BetRecord BettingRound::betXuezhang(int id, const PigCharacter red[5], const PigCharacter blue[5]) {
    BetRecord b; b.gamblerId = id; b.type = GAMBLER_XUEZHANG; b.name = "毕业学长";
    b.amount = randAmount() + 1000;  // 投注金额通常很大
    b.betDraw = false;

    // 故意押阵容分低或有短板的一方
    double rp = quickPower(red), bp = quickPower(blue);

    if (hasChar(red, CHAR_CUIPI)) { b.team = TEAM_RED; b.danmaku = "红队有脆皮猪？我就押红队，社会就是这样，逆风投才能暴富。"; }
    else if (hasChar(blue, CHAR_CUIPI)) { b.team = TEAM_BLUE; b.danmaku = "蓝队的脆皮猪是隐患，偏押这方。"; }
    else if (rp < bp) { b.team = TEAM_RED; b.danmaku = "红队战力低？我就押红队。这队悬，但赢了赚翻。"; }
    else if (bp < rp) { b.team = TEAM_BLUE; b.danmaku = "我押蓝，但蓝队可能翻车。"; }
    else { b.team = randTeam(); b.danmaku = "两边差不多，随便押。社会就是这样，赌一把。"; }

    if (hasChar((b.team == TEAM_RED) ? red : blue, CHAR_DAGONG))
        b.danmaku += " 打工猪的猝死是隐患，偏押这方。";

    b.oddsAtBet = (b.team == TEAM_RED) ? m_odds.redOdds() : m_odds.blueOdds();
    return b;
}
