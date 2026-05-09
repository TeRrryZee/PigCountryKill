#include "game_engine.h"
#include "ai_engine.h"
#include <cstring>

GameEngine::GameEngine() { srand((unsigned)time(0)); }
GameEngine::~GameEngine() { delete m_brain; }

// ==================== 牌堆 ====================
void GameEngine::buildDeck() {
    m_cardPile.clear();
    for (int i = 0; i < DECK_SIZE; i++)
        m_cardPile.push_back((unsigned char)i);
    // 洗牌
    for (int i = 0; i < DECK_SIZE; i++) {
        int j = rand() % DECK_SIZE;
        unsigned char t = m_cardPile[i];
        m_cardPile[i] = m_cardPile[j];
        m_cardPile[j] = t;
    }
}

unsigned char GameEngine::drawOne() {
    if (m_cardPile.empty()) {
        // 弃牌堆洗回抽牌堆
        if (!m_discardPile.empty()) {
            m_cardPile.swap(m_discardPile);
            for (int i = 0; i < (int)m_cardPile.size(); i++) {
                int j = rand() % m_cardPile.size();
                unsigned char t = m_cardPile[i];
                m_cardPile[i] = m_cardPile[j];
                m_cardPile[j] = t;
            }
            log("弃牌堆洗牌，重新放入牌堆(" + std::to_string(m_cardPile.size()) + "张)");
        }
        // 弃牌堆也空说明所有牌都在玩家手牌/装备区，无牌可抽
    }
    if (m_cardPile.empty()) {
        // 极端情况：无牌可抽，随便生成一张（不应发生）
        return (unsigned char)(rand() % DECK_SIZE);
    }
    unsigned char c = m_cardPile.front();
    m_cardPile.pop_front();
    return c;
}

// 将牌放入弃牌堆
void discardToPile(unsigned char cardId, std::deque<unsigned char>& pile) {
    pile.push_back(cardId);
}
#define DISCARD(c) m_discardPile.push_back(c)

// ==================== 工具 ====================
bool GameEngine::isAlive(int id) const { return m_players[id-1].alive; }

int GameEngine::nextAlive(int now) const {
    int p = now % m_n + 1;
    while (p != now && !isAlive(p)) p = p % m_n + 1;
    return p;
}

int GameEngine::distance(int a, int b) const {
    if (a == b) return 0;
    // 座位距离 (最短路径)
    int d1 = abs(a - b);
    int d2 = m_n - d1;
    int dist = d1 < d2 ? d1 : d2;
    // +1马 (防御)
    if (m_players[b-1].mount_p1 != 0xFF) dist++;
    // -1马 (进攻)
    if (m_players[a-1].mount_m1 != 0xFF) dist--;
    if (dist < 1) dist = 1;
    return dist;
}

void GameEngine::log(const std::string& s) { m_log.push_back(s); }

void GameEngine::checkWin() {
    // 反猪胜利: 主猪死亡 (除非只剩内奸)
    if (!isAlive(1)) {
        int aliveCnt = 0, njAlive = 0;
        for (auto& p : m_players) if (p.alive) { aliveCnt++; if (p.identity == ID_NJ) njAlive = 1; }
        if (aliveCnt == 1 && njAlive) { m_gameOver = true; m_gameResult = "内奸"; return; }
        m_gameOver = true; m_gameResult = "反猪"; return;
    }
    // 主猪胜利: 反猪和内奸全灭
    int rebelCnt = 0, spyCnt = 0;
    for (auto& p : m_players) {
        if (p.identity == ID_FP && p.alive) rebelCnt++;
        if (p.identity == ID_NJ && p.alive) spyCnt++;
    }
    if (rebelCnt == 0 && spyCnt == 0) { m_gameOver = true; m_gameResult = "主猪"; return; }
    // 内奸独活
    int aliveCnt = 0, spyAlive = 0;
    for (auto& p : m_players) { if (p.alive) { aliveCnt++; if (p.identity == ID_NJ) spyAlive = 1; } }
    if (aliveCnt == 1 && spyAlive) { m_gameOver = true; m_gameResult = "内奸"; }
}

// ==================== 摸牌 ====================
void GameEngine::drawCard(int pid, int cnt) {
    Player& p = m_players[pid-1];
    for (int i = 0; i < cnt; i++)
        p.hand.push_back(drawOne());
}

// ==================== 寻找目标 ====================
int GameEngine::findTarget(int pid) {
    Player& p = m_players[pid-1];
    // 反猪: 优先杀主猪→忠猪→非反猪
    if (p.identity == ID_FP) {
        if (isAlive(1)) return 1;
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].identity == ID_ZP)
                return i;
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].identity == ID_MP)
                return i;
        // 绝不打同伙反猪
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].identity != ID_FP)
                return i;
    }
    // 忠猪: 保护主猪，打明反→反猪→类反，绝不打主猪和忠猪
    if (p.identity == ID_ZP) {
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].is_rebel)
                return i;
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].identity == ID_FP)
                return i;
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].is_anti_mp)
                return i;
        // fallback: 绝不打主猪/忠猪/明忠
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].identity != ID_MP
                && m_players[i-1].identity != ID_ZP && !m_players[i-1].is_loyal)
                return i;
    }
    // 主猪: 打明反→类反→反猪，绝不打明忠
    if (p.identity == ID_MP) {
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].is_rebel)
                return i;
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].is_anti_mp)
                return i;
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && m_players[i-1].identity == ID_FP)
                return i;
        // fallback: 绝不打好身份(忠猪/明忠/内奸未知时排除非反)
        for (int i = 1; i <= m_n; i++)
            if (i != pid && isAlive(i) && !m_players[i-1].is_loyal
                && m_players[i-1].identity != ID_ZP)
                return i;
    }
    // 内奸AI: 平衡双方，最后收尾
    if (p.identity == ID_NJ) {
        int rebelAlive = 0, loyalAlive = 0;
        for (int i = 1; i <= m_n; i++) {
            if (!isAlive(i)) continue;
            if (m_players[i-1].identity == ID_FP) rebelAlive++;
            if (m_players[i-1].identity == ID_MP || m_players[i-1].identity == ID_ZP) loyalAlive++;
        }
        // 只剩1个对手 → 直接打
        if (rebelAlive + loyalAlive <= 1) {
            for (int i = 1; i <= m_n; i++)
                if (i != pid && isAlive(i)) return i;
        }
        // 反贼多 → 装忠打反
        if (rebelAlive > loyalAlive) {
            for (int i = 1; i <= m_n; i++)
                if (i != pid && isAlive(i) && m_players[i-1].is_rebel)
                    return i;
            // 没明反就打任意反猪
            for (int i = 1; i <= m_n; i++)
                if (i != pid && isAlive(i) && m_players[i-1].identity == ID_FP)
                    return i;
        }
        // 忠臣多 → 削忠
        if (loyalAlive > rebelAlive) {
            for (int i = 1; i <= m_n; i++)
                if (i != pid && isAlive(i) && m_players[i-1].identity == ID_ZP)
                    return i;
            // 忠猪打完了打主猪
            if (isAlive(1) && 1 != pid) return 1;
        }
        // 势均力敌 → 优先削弱强侧（HP最低的非己方）
        int bestTar = 0, bestHp = 99;
        for (int i = 1; i <= m_n; i++) {
            if (i == pid || !isAlive(i)) continue;
            if (m_players[i-1].hp < bestHp) { bestHp = m_players[i-1].hp; bestTar = i; }
        }
        if (bestTar) return bestTar;
    }
    return nextAlive(pid);
}

// ==================== 伤害/死亡 ====================
void GameEngine::takeDamage(int from, int to, int dmg) {
    if (m_gameOver || !isAlive(to)) return;
    Player& p = m_players[to-1];
    p.hp -= dmg;
    log("玩家" + std::to_string(to) + " 受到" + std::to_string(dmg) + "点伤害！HP:" + std::to_string(p.hp));

    // 濒死吃桃
    while (p.hp <= 0 && !p.hand.empty()) {
        bool ate = false;
        for (auto it = p.hand.begin(); it != p.hand.end(); ++it) {
            if (cardType(*it) == 'P') {
                m_discardPile.push_back(*it); p.hand.erase(it); p.hp++;
                log("玩家" + std::to_string(to) + " 吃桃自救！HP:" + std::to_string(p.hp));
                ate = true;
                break;
            }
        }
        if (!ate) break;
    }
    if (p.hp <= 0) playerDie(from, to);
}

void GameEngine::playerDie(int killer, int dead) {
    Player& d = m_players[dead-1];
    d.alive = false;
    log("玩家" + std::to_string(dead) + " 阵亡！");
    for (auto c : d.hand) m_discardPile.push_back(c);
    d.hand.clear();
    if (d.weapon  != 0xFF) { m_discardPile.push_back(d.weapon);  d.weapon  = 0xFF; }
    if (d.armor   != 0xFF) { m_discardPile.push_back(d.armor);   d.armor   = 0xFF; }
    if (d.mount_p1!= 0xFF) { m_discardPile.push_back(d.mount_p1);d.mount_p1= 0xFF; }
    if (d.mount_m1!= 0xFF) { m_discardPile.push_back(d.mount_m1);d.mount_m1= 0xFF; }
    d.delayed = 0xFF; d.kill_used = 0;
    d.is_loyal = d.is_rebel = d.is_anti_mp = false;

    if (d.identity == ID_FP) { drawCard(killer, 3); log("杀手" + std::to_string(killer) + " 摸3张牌（反猪奖励）"); }
    if (d.identity == ID_ZP && killer == 1) {
        Player& mp = m_players[0];
        for (auto c : mp.hand) m_discardPile.push_back(c);
        mp.hand.clear();
        if (mp.weapon  !=0xFF) { m_discardPile.push_back(mp.weapon);  mp.weapon  =0xFF; }
        if (mp.armor   !=0xFF) { m_discardPile.push_back(mp.armor);   mp.armor   =0xFF; }
        if (mp.mount_p1!=0xFF) { m_discardPile.push_back(mp.mount_p1); mp.mount_p1=0xFF; }
        if (mp.mount_m1!=0xFF) { m_discardPile.push_back(mp.mount_m1); mp.mount_m1=0xFF; }
        log("主猪杀死忠猪！清空所有手牌和装备！");
    }
    checkWin();
}

// ==================== 无懈可击 ====================
bool GameEngine::useWuxie(int start, int target, bool help) {
    int i = start;
    do {
        if (isAlive(i)) {
            Player& p = m_players[i-1];
            for (auto it = p.hand.begin(); it != p.hand.end(); ++it) {
                if (cardType(*it) != 'J') continue;

                bool can;
                if (m_brain)
                    can = m_brain->shouldWuxie(*this, i, target, help);
                else
                    can = useWuxieFallback(i, target, help);

                if (!can) continue;
                unsigned char jid = *it;
                m_discardPile.push_back(*it); p.hand.erase(it);
                // 主猪身份明牌，不设跳忠/跳反标记
                if (p.identity != ID_MP) {
                    if (help) p.is_loyal = true; else p.is_rebel = true;
                }
                log("玩家" + std::to_string(i) + " 使用无懈可击！");
                return true;
            }
        }
        i = i % m_n + 1;
    } while (i != start);
    return false;
}

// ==================== 决斗 ====================
void GameEngine::fight(int a, int b) {
    if (m_gameOver || !isAlive(a) || !isAlive(b)) return;
    log("玩家" + std::to_string(a) + " 对 玩家" + std::to_string(b) + " 发起决斗！");
    if (useWuxie(a, b, true)) return;

    while (true) {
        // b 先出杀
        auto itB = std::find_if(m_players[b-1].hand.begin(), m_players[b-1].hand.end(),
                                [](unsigned char c){ return cardType(c) == 'K'; });
        if (itB == m_players[b-1].hand.end()) { takeDamage(a, b); return; }
        m_discardPile.push_back(*itB); m_players[b-1].hand.erase(itB);

        auto itA = std::find_if(m_players[a-1].hand.begin(), m_players[a-1].hand.end(),
                                [](unsigned char c){ return cardType(c) == 'K'; });
        if (itA == m_players[a-1].hand.end()) { takeDamage(b, a); return; }
        m_discardPile.push_back(*itA); m_players[a-1].hand.erase(itA);
    }
}

// ==================== 群体锦囊 ====================
void GameEngine::areaSpell(int caster, char type) {
    if (m_gameOver) return;
    const char* name = (type == 'N') ? "南蛮入侵" : "万箭齐发";
    char need = (type == 'N') ? 'K' : 'D';
    log("玩家" + std::to_string(caster) + " 使用" + name + "！");

    for (int i = nextAlive(caster); i != caster; i = nextAlive(i)) {
        if (!isAlive(i)) continue;
        // 无懈可击 (帮被指定者抵消)
        bool negated = false;
        int checkStart = caster;
        do {
            if (!isAlive(checkStart)) { checkStart = nextAlive(checkStart); continue; }
            auto& hp = m_players[checkStart-1].hand;
            auto it = std::find_if(hp.begin(), hp.end(),
                                   [](unsigned char c){ return cardType(c) == 'J'; });
            if (it == hp.end()) { checkStart = nextAlive(checkStart); continue; }
            bool can = false;
            if (checkStart == caster)
                can = m_players[checkStart-1].identity == ID_FP && m_players[i-1].is_rebel;
            else if (m_players[checkStart-1].is_rebel)
                can = m_players[i-1].is_rebel;
            if (can) {
                m_discardPile.push_back(*it); hp.erase(it); negated = true;
                log("玩家" + std::to_string(checkStart) + " 使用无懈可击，抵消" + name + "对玩家" + std::to_string(i));
                break;
            }
            checkStart = nextAlive(checkStart);
        } while (checkStart != caster);
        if (negated) continue;

        // 防具八卦阵自动判定
        if (need == 'D' && m_players[i-1].armor != 0xFF &&
            strcmp(cardName(m_players[i-1].armor), "八卦阵") == 0) {
            unsigned char judge = drawOne();
            m_discardPile.push_back(judge);  // 判定牌进弃牌堆
            if (cardSuit(judge) == SUIT_HEART || cardSuit(judge) == SUIT_DIAMOND) {
                log("玩家" + std::to_string(i) + " 八卦阵判定红牌，自动抵消！");
                continue;
            }
            log("玩家" + std::to_string(i) + " 八卦阵判定黑牌，失效");
        }

        auto it = std::find_if(m_players[i-1].hand.begin(), m_players[i-1].hand.end(),
                               [need](unsigned char c){ return cardType(c) == need; });
        if (it != m_players[i-1].hand.end()) {
            m_discardPile.push_back(*it); m_players[i-1].hand.erase(it);
        } else {
            takeDamage(caster, i);
            if (caster == 1 && !m_players[i-1].is_loyal && !m_players[i-1].is_rebel
                && m_players[i-1].identity != ID_NJ) {
                m_players[i-1].is_anti_mp = true;
                log("主猪将玩家" + std::to_string(i) + " 标记为类反猪！");
            }
        }
    }
}

// ==================== 单体锦囊 ====================
void GameEngine::dismantle(int from, int to) {
    if (!isAlive(to)) return;
    log("玩家" + std::to_string(from) + " 对 玩家" + std::to_string(to) + " 使用过河拆桥！");
    if (useWuxie(from, to, false)) return;

    Player& t = m_players[to-1];
    // 优先拆装备，再拆手牌 (拆掉的装备进弃牌堆)
    if (t.weapon != 0xFF) {
        log("拆掉玩家" + std::to_string(to) + " 的武器:" + cardName(t.weapon));
        m_discardPile.push_back(t.weapon); t.weapon = 0xFF; return;
    }
    if (t.armor != 0xFF) {
        log("拆掉玩家" + std::to_string(to) + " 的防具:" + cardName(t.armor));
        m_discardPile.push_back(t.armor); t.armor = 0xFF; return;
    }
    if (t.mount_p1 != 0xFF) {
        log("拆掉玩家" + std::to_string(to) + " 的+1坐骑:" + cardName(t.mount_p1));
        m_discardPile.push_back(t.mount_p1); t.mount_p1 = 0xFF; return;
    }
    if (t.mount_m1 != 0xFF) {
        log("拆掉玩家" + std::to_string(to) + " 的-1坐骑:" + cardName(t.mount_m1));
        m_discardPile.push_back(t.mount_m1); t.mount_m1 = 0xFF; return;
    }
    if (!t.hand.empty()) {
        int ri = rand() % t.hand.size();
        auto it = t.hand.begin(); std::advance(it, ri);
        log("拆掉玩家" + std::to_string(to) + " 的手牌:" + cardName(*it));
        m_discardPile.push_back(*it); t.hand.erase(it); return;
    }
    log("玩家" + std::to_string(to) + " 无牌可拆");
}

void GameEngine::stealCard(int from, int to) {
    if (!isAlive(to)) return;
    if (distance(from, to) > 1) {
        log("距离不足，顺手牵羊失败！");
        return;
    }
    log("玩家" + std::to_string(from) + " 对 玩家" + std::to_string(to) + " 使用顺手牵羊！");
    if (useWuxie(from, to, false)) return;

    Player& t = m_players[to-1];
    if (!t.hand.empty()) {
        int ri = rand() % t.hand.size();
        auto it = t.hand.begin(); std::advance(it, ri);
        unsigned char c = *it; t.hand.erase(it);
        m_players[from-1].hand.push_back(c);
        log("玩家" + std::to_string(from) + " 顺走" + cardName(c));
        return;
    }
    log("玩家" + std::to_string(to) + " 无手牌可顺");
}

void GameEngine::garden(int caster) {
    log("玩家" + std::to_string(caster) + " 使用桃园结义！");
    if (useWuxie(caster, caster, true)) return;
    for (int i = 1; i <= m_n; i++) {
        if (isAlive(i) && m_players[i-1].hp < m_players[i-1].maxHp) {
            m_players[i-1].hp++;
            log("玩家" + std::to_string(i) + " 回复1点体力，HP:" + std::to_string(m_players[i-1].hp));
        }
    }
}

void GameEngine::createCards(int pid) {
    log("玩家" + std::to_string(pid) + " 使用无中生有，摸2张牌！");
    drawCard(pid, 2);
}

void GameEngine::borrowKnife(int caster) {
    log("玩家" + std::to_string(caster) + " 使用借刀杀人！");
    // 找有武器的目标
    int tar = 0;
    for (int i = 1; i <= m_n; i++) {
        if (i != caster && isAlive(i) && m_players[i-1].weapon != 0xFF) {
            tar = i; break;
        }
    }
    if (!tar) { log("无人装备武器，借刀杀人无效"); return; }

    int victim = findTarget(tar);
    if (!victim || victim == caster) victim = nextAlive(caster);
    if (victim == tar) victim = nextAlive(victim);

    if (useWuxie(caster, tar, false)) return;

    // 简化：目标出杀打victim，否则caster拿走武器
    auto it = std::find_if(m_players[tar-1].hand.begin(), m_players[tar-1].hand.end(),
                           [](unsigned char c){ return cardType(c) == 'K'; });
    if (it != m_players[tar-1].hand.end()) {
        m_discardPile.push_back(*it); m_players[tar-1].hand.erase(it);
        log("玩家" + std::to_string(tar) + " 出杀攻击玩家" + std::to_string(victim));
        // 检查闪
        auto dit = std::find_if(m_players[victim-1].hand.begin(), m_players[victim-1].hand.end(),
                                [](unsigned char c){ return cardType(c) == 'D'; });
        if (dit != m_players[victim-1].hand.end()) {
            m_discardPile.push_back(*dit); m_players[victim-1].hand.erase(dit);
            log("玩家" + std::to_string(victim) + " 出闪抵消");
        } else {
            takeDamage(tar, victim);
        }
    } else {
        unsigned char wp = m_players[tar-1].weapon;
        m_players[tar-1].weapon = 0xFF;
        m_players[caster-1].hand.push_back(wp);
        log("玩家" + std::to_string(caster) + " 拿走玩家" + std::to_string(tar) + " 的武器:" + cardName(wp));
    }
}

// ==================== 延时锦囊 ====================
void GameEngine::placeDelayed(int target, unsigned char cardId) {
    if (m_players[target-1].delayed != 0xFF) {
        log("玩家" + std::to_string(target) + " 判定区已有牌，覆盖");
    }
    m_players[target-1].delayed = cardId;
    log("玩家" + std::to_string(target) + " 被贴了" + cardName(cardId));
}

bool GameEngine::checkDelayed(int pid) {
    Player& p = m_players[pid-1];
    if (p.delayed == 0xFF) return false;

    unsigned char dc = p.delayed;
    p.delayed = 0xFF;

    if (cardType(dc) == 'L') { // 乐不思蜀
        unsigned char judge = drawOne();
        log("玩家" + std::to_string(pid) + " 乐不思蜀判定:" + cardName(judge));
        m_discardPile.push_back(judge);  // 判定牌进弃牌堆
        if (cardSuit(judge) != SUIT_HEART) {
            log("判定非红桃！跳过出牌阶段");
            m_discardPile.push_back(dc);  // 乐不思蜀进弃牌堆
            return true;
        }
        log("判定红桃，乐不思蜀失效");
        m_discardPile.push_back(dc);  // 失效的乐不思蜀也进弃牌堆
    } else if (cardType(dc) == 'T') { // 闪电
        unsigned char judge = drawOne();
        log("玩家" + std::to_string(pid) + " 闪电判定:" + cardName(judge));
        m_discardPile.push_back(judge);  // 判定牌进弃牌堆
        if (cardSuit(judge) == SUIT_SPADE && cardRank(judge) >= 2 && cardRank(judge) <= 9) {
            log("判定黑桃2-9！受3点雷电伤害！");
            m_discardPile.push_back(dc);  // 闪电进弃牌堆
            takeDamage(0, pid, 3);
        } else {
            log("判定不中，闪电传给下一家");
            int next = nextAlive(pid);
            m_players[next-1].delayed = dc;  // 闪电传递，不弃
        }
    }
    return false;
}

// ==================== 装备 ====================
void GameEngine::replaceEquipment(int pid, unsigned char cardId) {
    Player& p = m_players[pid-1];
    const CardDef& def = cardDef(cardId);

    if (def.range > 0) { // 武器
        if (p.weapon != 0xFF) {
            log("玩家" + std::to_string(pid) + " 更换武器:" + cardName(p.weapon) + " → " + def.name);
            m_discardPile.push_back(p.weapon);
        }
        p.weapon = cardId;
    } else if (def.mountDist > 0) { // +1坐骑
        if (p.mount_p1 != 0xFF) {
            log("玩家" + std::to_string(pid) + " 更换+1坐骑");
            m_discardPile.push_back(p.mount_p1);
        }
        p.mount_p1 = cardId;
    } else if (def.mountDist < 0) { // -1坐骑
        if (p.mount_m1 != 0xFF) {
            log("玩家" + std::to_string(pid) + " 更换-1坐骑");
            m_discardPile.push_back(p.mount_m1);
        }
        p.mount_m1 = cardId;
    } else { // 防具
        if (p.armor != 0xFF) {
            log("玩家" + std::to_string(pid) + " 更换防具");
            m_discardPile.push_back(p.armor);
        }
        p.armor = cardId;
    }
}

// ==================== 出牌 ====================
ActionInfo GameEngine::playKill(int pid, unsigned char cardId) {
    ActionInfo ai; ai.from = pid; ai.card = cardId;
    Player& p = m_players[pid-1];
    const CardDef& def = cardDef(cardId);

    int tar = findTarget(pid);
    int wpRange = (p.weapon != 0xFF) ? cardDef(p.weapon).range : 1;
    if (tar && distance(pid, tar) > wpRange) {
        // 距离不足，尝试找一个范围内的目标
        int alt = 0;
        for (int i = nextAlive(pid); i != pid; i = nextAlive(i)) {
            if (distance(pid, i) <= wpRange) { alt = i; break; }
        }
        if (!alt) { ai.type = ActionInfo::NONE; return ai; } // 杀不了
        tar = alt;
    }
    if (!tar) { ai.type = ActionInfo::NONE; return ai; }

    ai.type = ActionInfo::KILL; ai.to = tar;
    ai.msg = "玩家" + std::to_string(pid) + " 对 玩家" + std::to_string(tar) + " 使用杀！";
    log(ai.msg);

    // 检查闪 (考虑青釭剑无视防具)
    bool ignoreArmor = (p.weapon != 0xFF && strcmp(cardName(p.weapon), "青釭剑") == 0);

    // 防具八卦阵
    bool armorBlocked = false;
    if (!ignoreArmor && m_players[tar-1].armor != 0xFF &&
        strcmp(cardName(m_players[tar-1].armor), "八卦阵") == 0) {
        unsigned char judge = drawOne();
        m_discardPile.push_back(judge);  // 判定牌进弃牌堆
        if (cardSuit(judge) == SUIT_HEART || cardSuit(judge) == SUIT_DIAMOND) {
            log("玩家" + std::to_string(tar) + " 八卦阵判定红牌，自动闪避！");
            armorBlocked = true;
        }
    }

    if (!armorBlocked) {
        auto it = std::find_if(m_players[tar-1].hand.begin(), m_players[tar-1].hand.end(),
                               [](unsigned char c){ return cardType(c) == 'D'; });
        if (it != m_players[tar-1].hand.end()) {
            m_discardPile.push_back(*it); m_players[tar-1].hand.erase(it);
            log("玩家" + std::to_string(tar) + " 使用闪抵消！");
        } else {
            takeDamage(pid, tar);
            // 麒麟弓：拆坐骑
            if (p.weapon != 0xFF && strcmp(cardName(p.weapon), "麒麟弓") == 0) {
                if (m_players[tar-1].mount_p1 != 0xFF) {
                    log("麒麟弓效果：拆掉玩家" + std::to_string(tar) + " 的+1坐骑");
                    m_discardPile.push_back(m_players[tar-1].mount_p1);
                    m_players[tar-1].mount_p1 = 0xFF;
                } else if (m_players[tar-1].mount_m1 != 0xFF) {
                    log("麒麟弓效果：拆掉玩家" + std::to_string(tar) + " 的-1坐骑");
                    m_discardPile.push_back(m_players[tar-1].mount_m1);
                    m_players[tar-1].mount_m1 = 0xFF;
                }
            }
            // 雌雄双股剑：异性效果 (简化：对方随机弃1牌)
            if (p.weapon != 0xFF && strcmp(cardName(p.weapon), "雌雄双股剑") == 0) {
                if (!m_players[tar-1].hand.empty()) {
                    int ri = rand() % m_players[tar-1].hand.size();
                    auto hit = m_players[tar-1].hand.begin(); std::advance(hit, ri);
                    m_discardPile.push_back(*hit); m_players[tar-1].hand.erase(hit);
                    log("雌雄双股剑效果：玩家" + std::to_string(tar) + " 弃1牌");
                }
            }
        }
    }
    return ai;
}

ActionInfo GameEngine::playEquipment(int pid, unsigned char cardId) {
    ActionInfo ai; ai.from = pid; ai.card = cardId; ai.to = pid;
    ai.type = ActionInfo::EQUIP;
    ai.msg = "玩家" + std::to_string(pid) + " 装备" + cardName(cardId);
    log(ai.msg);
    replaceEquipment(pid, cardId);
    return ai;
}

ActionInfo GameEngine::playOneCard(int pid) {
    ActionInfo ai; ai.from = pid;
    Player& p = m_players[pid-1];
    if (p.hand.empty()) return ai;

    unsigned char cardId = p.hand.front(); p.hand.pop_front();
    ai.card = cardId;
    char ct = cardType(cardId);
    bool used = true;

    if (ct == 'P') {
        if (p.hp < p.maxHp) {
            p.hp++;
            ai.type = ActionInfo::HEAL; ai.to = pid;
            ai.msg = "玩家" + std::to_string(pid) + " 使用桃，HP:" + std::to_string(p.hp);
            log(ai.msg);
        } else { used = false; }
    }
    else if (ct == 'E') { return playEquipment(pid, cardId); }
    else if (ct == 'K') {
        bool canKill = (p.weapon != 0xFF && strcmp(cardName(p.weapon), "诸葛连弩") == 0) || p.kill_used < 1;
        if (canKill) {
            p.kill_used++;
            return playKill(pid, cardId);
        } else { used = false; }
    }
    else if (ct == 'F') {
        int tar = findTarget(pid);
        if (tar) {
            ai.type = ActionInfo::DUEL; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 对 玩家" + std::to_string(tar) + " 发起决斗！";
            log(ai.msg);
            fight(pid, tar);
        } else { used = false; }
    }
    else if (ct == 'N' || ct == 'W') {
        ai.type = ActionInfo::AREA_SPELL; ai.to = 0;
        ai.msg = "玩家" + std::to_string(pid) + " 使用" + cardName(cardId) + "！";
        areaSpell(pid, ct);
    }
    else if (ct == 'J') {
        used = false; // 回合内不主动用
    }
    else if (ct == 'G') {
        int tar = findTarget(pid);
        if (tar) { ai.type = ActionInfo::DISMANTLE; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 使用过河拆桥！";
            dismantle(pid, tar); } else { used = false; }
    }
    else if (ct == 'S') {
        int tar = findTarget(pid);
        if (tar) { ai.type = ActionInfo::STEAL; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 使用顺手牵羊！";
            stealCard(pid, tar); } else { used = false; }
    }
    else if (ct == 'C') { ai.type = ActionInfo::DRAW; ai.to = pid; createCards(pid); }
    else if (ct == 'Y') { ai.type = ActionInfo::GARDEN; ai.to = 0; garden(pid); }
    else if (ct == 'B') { ai.type = ActionInfo::DUEL; ai.to = findTarget(pid); borrowKnife(pid); }
    else if (ct == 'L') { int tar = findTarget(pid);
        ai.type = ActionInfo::DELAYED; ai.to = tar;
        ai.msg = "玩家" + std::to_string(pid) + " 贴乐不思蜀→玩家" + std::to_string(tar);
        log(ai.msg); placeDelayed(tar, cardId); }
    else if (ct == 'T') {
        ai.type = ActionInfo::DELAYED; ai.to = pid;
        ai.msg = "玩家" + std::to_string(pid) + " 使用闪电！";
        log(ai.msg); placeDelayed(pid, cardId);
    }
    else if (ct == 'H') { // 五谷丰登: 简化处理
        ai.type = ActionInfo::DRAW; ai.to = 0;
        ai.msg = "玩家" + std::to_string(pid) + " 使用五谷丰登，全体摸牌";
        log(ai.msg);
        int alive = 0;
        for (int i = 1; i <= m_n; i++) if (isAlive(i)) alive++;
        for (int i = 1; i <= m_n; i++) if (isAlive(i)) drawCard(i, 1);
    }
    else { used = false; }

    if (!used) p.hand.push_back(cardId);
    else m_discardPile.push_back(cardId);
    return ai;
}

// ==================== 按 AI 决策出牌 ====================
ActionInfo GameEngine::executeCardDecision(int pid, unsigned char cardId, int target) {
    ActionInfo ai; ai.from = pid; ai.card = cardId;
    Player& p = m_players[pid-1];
    char ct = cardType(cardId);

    if (ct == 'P') {
        p.hp++;
        ai.type = ActionInfo::HEAL; ai.to = pid;
        ai.msg = "玩家" + std::to_string(pid) + " 使用桃，HP:" + std::to_string(p.hp);
        log(ai.msg);
    }
    else if (ct == 'E') { return playEquipment(pid, cardId); }
    else if (ct == 'K') {
        p.kill_used++;
        return playKill(pid, cardId);
    }
    else if (ct == 'F') {
        ai.type = ActionInfo::DUEL; ai.to = target;
        ai.msg = "玩家" + std::to_string(pid) + " 对 玩家" + std::to_string(target) + " 发起决斗！";
        log(ai.msg);
        fight(pid, target);
    }
    else if (ct == 'N' || ct == 'W') {
        ai.type = ActionInfo::AREA_SPELL; ai.to = 0;
        ai.msg = "玩家" + std::to_string(pid) + " 使用" + cardName(cardId) + "！";
        areaSpell(pid, ct);
    }
    else if (ct == 'J') {
        // 不在自己回合主动使用
    }
    else if (ct == 'G') {
        ai.type = ActionInfo::DISMANTLE; ai.to = target;
        ai.msg = "玩家" + std::to_string(pid) + " 使用过河拆桥！";
        dismantle(pid, target);
    }
    else if (ct == 'S') {
        ai.type = ActionInfo::STEAL; ai.to = target;
        ai.msg = "玩家" + std::to_string(pid) + " 使用顺手牵羊！";
        stealCard(pid, target);
    }
    else if (ct == 'C') { ai.type = ActionInfo::DRAW; ai.to = pid; createCards(pid); }
    else if (ct == 'Y') { ai.type = ActionInfo::GARDEN; ai.to = 0; garden(pid); }
    else if (ct == 'B') { ai.type = ActionInfo::DUEL; ai.to = target; borrowKnife(pid); }
    else if (ct == 'L') {
        ai.type = ActionInfo::DELAYED; ai.to = target;
        ai.msg = "玩家" + std::to_string(pid) + " 贴乐不思蜀→玩家" + std::to_string(target);
        log(ai.msg); placeDelayed(target, cardId);
    }
    else if (ct == 'T') {
        ai.type = ActionInfo::DELAYED; ai.to = pid;
        ai.msg = "玩家" + std::to_string(pid) + " 使用闪电！";
        log(ai.msg); placeDelayed(pid, cardId);
    }
    else if (ct == 'H') {
        ai.type = ActionInfo::DRAW; ai.to = 0;
        ai.msg = "玩家" + std::to_string(pid) + " 使用五谷丰登，全体摸牌";
        log(ai.msg);
        int alive = 0;
        for (int i = 1; i <= m_n; i++) if (isAlive(i)) alive++;
        for (int i = 1; i <= m_n; i++) if (isAlive(i)) drawCard(i, 1);
    }

    m_discardPile.push_back(cardId);
    return ai;
}

// ==================== AI Fallback 方法 ====================
int GameEngine::findTargetFallback(int pid) {
    return findTarget(pid);
}

bool GameEngine::useWuxieFallback(int decider, int target, bool help) {
    const Player& p = m_players[decider-1];
    if (help)
        return (p.identity == ID_MP && (target == 1 || m_players[target-1].is_loyal)) ||
               (p.identity == ID_ZP && (target == 1 || m_players[target-1].is_loyal)) ||
               (p.identity == ID_FP && m_players[target-1].is_rebel) ||
               (p.identity == ID_NJ);
    else
        return (p.identity == ID_MP && m_players[target-1].is_rebel) ||
               (p.identity == ID_ZP && m_players[target-1].is_rebel) ||
               (p.identity == ID_FP && target == 1) ||
               (p.identity == ID_NJ);
}

// ==================== 主步骤 ====================
ActionInfo GameEngine::step() {
    if (m_gameOver) return {};

    if (m_phase == PHASE_START) {
        if (!isAlive(m_currentPlayer)) {
            m_currentPlayer = nextAlive(m_currentPlayer);
            return {};
        }
        m_phase = PHASE_DRAW;
        m_drawCount = 2;
        m_turnFirstStep = true;
        ActionInfo ai; ai.type = ActionInfo::TURN_START; ai.from = m_currentPlayer;
        ai.msg = "========== 玩家" + std::to_string(m_currentPlayer) + " 回合开始 ==========";
        log(ai.msg);
        return ai;
    }

    if (m_phase == PHASE_DRAW) {
        if (m_drawCount > 0) {
            unsigned char c = drawOne();
            m_players[m_currentPlayer-1].hand.push_back(c);
            m_drawCount--;
            ActionInfo ai; ai.type = ActionInfo::DRAW; ai.from = m_currentPlayer; ai.card = c;
            ai.msg = "玩家" + std::to_string(m_currentPlayer) + " 摸牌：" + cardName(c);
            log(ai.msg);
            return ai;
        }
        // 摸牌结束，检查延时锦囊
        if (checkDelayed(m_currentPlayer)) {
            m_phase = PHASE_END; // 跳过出牌
            return {};
        }
        m_phase = PHASE_PLAY;
        m_handIdx = 0;
        m_players[m_currentPlayer-1].kill_used = 0;
    }

    if (m_phase == PHASE_PLAY) {
        Player& p = m_players[m_currentPlayer-1];

        if (m_brain) {
            // 新 AI 路径：每次 step() 问 AI 一个决策
            if (m_aiPlan.empty() && !p.hand.empty()) {
                m_aiPlan = m_brain->planTurn(*this, m_currentPlayer);
            }

            if (!m_aiPlan.empty()) {
                AIDecision d = m_aiPlan.front();
                m_aiPlan.clear(); // 每次只取一个决策，下个 step() 重新规划

                if (d.skip) {
                    m_phase = PHASE_END;
                    return {};
                }

                auto it = std::find(p.hand.begin(), p.hand.end(), d.card);
                if (it != p.hand.end()) {
                    p.hand.erase(it);
                    return executeCardDecision(m_currentPlayer, d.card, d.target);
                }
                return {};
            }
            m_phase = PHASE_END;
        } else {
            // 旧 AI 路径（向后兼容，无 AIBrain 时使用）
            if (m_handIdx < (int)p.hand.size()) {
                m_handIdx++;
                return playOneCard(m_currentPlayer);
            }
            m_phase = PHASE_END;
        }
    }

    if (m_phase == PHASE_END) {
        // 手牌上限 = 当前体力，多的弃掉
        Player& cp = m_players[m_currentPlayer-1];
        if (cp.alive && cp.hp > 0 && (int)cp.hand.size() > cp.hp) {
            int drop = (int)cp.hand.size() - cp.hp;
            log("玩家" + std::to_string(m_currentPlayer) + " 手牌超上限，弃" + std::to_string(drop) + "张");
            for (int i = 0; i < drop && !cp.hand.empty(); i++) {
                int ri = rand() % cp.hand.size();
                auto it = cp.hand.begin(); std::advance(it, ri);
                m_discardPile.push_back(*it);
                cp.hand.erase(it);
            }
        }
        ActionInfo ai; ai.type = ActionInfo::TURN_END; ai.from = m_currentPlayer;
        ai.msg = "========== 玩家" + std::to_string(m_currentPlayer) + " 回合结束 ==========";
        log(ai.msg);
        m_currentPlayer = nextAlive(m_currentPlayer);
        m_phase = PHASE_START;
        return ai;
    }

    return {};
}

// ==================== 初始化 ====================
void GameEngine::initRandom() {
    int cnt = rand() % 6 + 5;  // 最少5人
    initFixed(cnt);
}

void GameEngine::initFixed(int cnt) {
    m_players.clear(); m_cardPile.clear(); m_log.clear();
    m_aiPlan.clear();
    m_gameOver = false; m_gameResult = "";
    m_currentPlayer = 1;
    m_phase = PHASE_START;
    m_n = cnt < 5 ? 5 : (cnt > 10 ? 10 : cnt);
    m_players.resize(m_n);

    // 玩家
    m_players[0].id = 1; m_players[0].identity = ID_MP;
    m_players[0].hp = MAX_HP + 1;  // 主猪+1血
    m_players[0].maxHp = MAX_HP + 1;
    m_players[0].alive = true;

    // 分配身份
    // 奇数人数: 1内奸, 反猪=(n-1)/2, 正派(含主猪)=(n-1)/2
    // 偶数人数: 0内奸, 反猪=n/2, 正派=n/2
    int spyCnt = (m_n % 2 == 1) ? 1 : 0;
    int rebels = (m_n - spyCnt) / 2;
    // loyalists = m_n - rebels - spyCnt  (含主猪)
    std::vector<int> idxs;
    for (int i = 1; i < m_n; i++) idxs.push_back(i);
    // 分配内奸
    if (spyCnt) {
        int ri = rand() % idxs.size();
        m_players[idxs[ri]].id = idxs[ri] + 1;
        m_players[idxs[ri]].identity = ID_NJ;
        m_players[idxs[ri]].hp = MAX_HP;
        m_players[idxs[ri]].alive = true;
        idxs.erase(idxs.begin() + ri);
    }
    // 分配反猪
    for (int i = 0; i < rebels; i++) {
        int ri = rand() % idxs.size();
        m_players[idxs[ri]].id = idxs[ri] + 1;
        m_players[idxs[ri]].identity = ID_FP;
        m_players[idxs[ri]].hp = MAX_HP;
        m_players[idxs[ri]].alive = true;
        idxs.erase(idxs.begin() + ri);
    }
    // 剩余为忠猪
    for (int i : idxs) {
        m_players[i].id = i + 1;
        m_players[i].identity = ID_ZP;
        m_players[i].hp = MAX_HP;
        m_players[i].alive = true;
    }

    // 构建牌堆 (104张)
    buildDeck();

    // 初始4张手牌
    for (auto& p : m_players)
        for (int i = 0; i < 4; i++) p.hand.push_back(drawOne());

    // 创建 AI（如果还没有）
    if (!m_brain) m_brain = new AIBrain();

    log("游戏初始化完成！玩家数：" + std::to_string(m_n));
    log("1号为主猪，牌堆104张(标准2套)");
}
