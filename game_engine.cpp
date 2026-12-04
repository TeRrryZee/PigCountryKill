#include "game_engine.h"
#include "ai_engine.h"
#include "app_state.h"
#include "debug_log.h"
#include <cstring>
#include <fstream>
#include <sstream>

GameEngine::GameEngine() { srand((unsigned)time(0)); }
GameEngine::~GameEngine() { delete m_brain; }

// ==================== 牌堆 ====================
void GameEngine::buildDeck() {
    m_cardPile.clear();
    for (int i = 0; i < DECK_SIZE; i++)
        m_cardPile.push_back((unsigned char)i);
    // 洗牌
    int deckSize = (int)m_cardPile.size();
    for (int i = 0; i < deckSize; i++) {
        int j = rand() % deckSize;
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

// 验证牌总数 = 162
int GameEngine::countAllCards() const {
    int count = (int)m_cardPile.size() + (int)m_discardPile.size();
    for (const auto& p : m_players) {
        count += (int)p.hand.size();
        if (p.weapon != 0xFF) count++;
        if (p.armor != 0xFF) count++;
        if (p.mount_p1 != 0xFF) count++;
        if (p.mount_m1 != 0xFF) count++;
        if (p.delayed != 0xFF) count++;
    }
    return count;
}

bool GameEngine::validateCardOwnership(std::string* error) const {
    int seen[DECK_SIZE] = {0};

    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };

    auto addCard = [&](unsigned char card, const std::string& owner) -> bool {
        int id = (int)card;
        if (id < 0 || id >= DECK_SIZE)
            return fail(owner + " has invalid card id " + std::to_string(id));
        seen[id]++;
        if (seen[id] > 1)
            return fail("card " + std::to_string(id) + " appears more than once at " + owner);
        return true;
    };

    for (unsigned char card : m_cardPile)
        if (!addCard(card, "draw pile")) return false;
    for (unsigned char card : m_discardPile)
        if (!addCard(card, "discard pile")) return false;

    for (int i = 0; i < (int)m_players.size(); ++i) {
        const Player& p = m_players[i];
        std::string owner = "player " + std::to_string(i + 1);
        for (unsigned char card : p.hand)
            if (!addCard(card, owner + " hand")) return false;
        if (p.weapon != 0xFF && !addCard(p.weapon, owner + " weapon")) return false;
        if (p.armor != 0xFF && !addCard(p.armor, owner + " armor")) return false;
        if (p.mount_p1 != 0xFF && !addCard(p.mount_p1, owner + " +1 mount")) return false;
        if (p.mount_m1 != 0xFF && !addCard(p.mount_m1, owner + " -1 mount")) return false;
        if (p.delayed != 0xFF && !addCard(p.delayed, owner + " delayed area")) return false;
    }

    for (int id = 0; id < DECK_SIZE; ++id) {
        if (seen[id] == 0)
            return fail("card " + std::to_string(id) + " is missing");
    }

    if (error) error->clear();
    return true;
}

// 从牌组.txt加载自定义牌组
void GameEngine::loadCustomDeck() {
    // 使用硬编码的162张牌组(CARD_DEFS)，无需运行时解析
    // 牌组已经在 cards.h 中定义为 CARD_DEFS[]
    (void)this; // 静态方法占位
}

// 将牌放入弃牌堆
void discardToPile(unsigned char cardId, std::deque<unsigned char>& pile) {
    pile.push_back(cardId);
}
#define DISCARD(c) m_discardPile.push_back(c)

// ==================== 工具 ====================
bool GameEngine::isAlive(int id) const { return id > 0 && id <= m_n && m_players[id-1].alive; }

int GameEngine::nextAlive(int now) const {
    int p = now % m_n + 1;
    while (p != now && !isAlive(p)) p = p % m_n + 1;
    return p;
}

int GameEngine::distance(int a, int b) {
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
    onDistanceCheck(a, b, dist);
    return dist;
}

void GameEngine::log(const std::string& s) {
    if (g_app && g_app->devMode) return;  // 开发模式零日志
    m_log.push_back(s);
}

void GameEngine::checkWin() {
    // 团队模式：胜负由 TeamBattleEngine 判定
    if (g_app->mode == MODE_TEAM_BATTLE) return;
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

void GameEngine::checkRoundLimit() {
    if (m_gameOver || g_app->mode == MODE_TEAM_BATTLE) return;
    constexpr int MAX_CLASSIC_ROUNDS = 60;
    if (m_round <= MAX_CLASSIC_ROUNDS) return;

    int loyalHp = 0, rebelHp = 0, spyHp = 0;
    int loyalAlive = 0, rebelAlive = 0, spyAlive = 0;
    for (const auto& p : m_players) {
        if (!p.alive) continue;
        if (p.identity == ID_FP) {
            rebelAlive++;
            rebelHp += p.hp;
        } else if (p.identity == ID_NJ) {
            spyAlive++;
            spyHp += p.hp;
        } else {
            loyalAlive++;
            loyalHp += p.hp;
        }
    }

    int loyalScore = loyalAlive * 10 + loyalHp;
    int rebelScore = rebelAlive * 10 + rebelHp;
    int spyScore = spyAlive * 10 + spyHp;

    if (spyScore > loyalScore && spyScore > rebelScore) {
        m_gameResult = "内奸";
    } else if (rebelScore > loyalScore) {
        m_gameResult = "反猪";
    } else {
        m_gameResult = "主猪";
    }
    m_gameOver = true;
    log("经典局超过60轮，按存活势力裁定：" + m_gameResult);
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

    // 团队模式：始终选对手队伍
    if (g_app->mode == MODE_TEAM_BATTLE) {
        Team myTeam = g_app->teamBattle.playerTeam(pid);
        // 按 HP 从低到高优先攻击对手
        int best = 0, bestHp = 999;
        for (int i = 1; i <= m_n; i++) {
            if (i == pid || !isAlive(i)) continue;
            if (g_app->teamBattle.playerTeam(i) == myTeam) continue;
            if (m_players[i-1].hp < bestHp) { bestHp = m_players[i-1].hp; best = i; }
        }
        if (best > 0) return best;
        // 没对手了（全灭）→ 返回0
        return 0;
    }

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
    p.damage_taken += dmg;
    p.hp -= dmg;
    log("玩家" + std::to_string(to) + " 受到" + std::to_string(dmg) + "点伤害！HP:" + std::to_string(p.hp));

    // 铁索连环: 连锁伤害传播
    if (p.chained_with != 0xFF) {
        unsigned char chainTarget = p.chained_with;
        p.chained_with = 0xFF;
        if (chainTarget <= (unsigned char)m_n && isAlive(chainTarget) && chainTarget != to) {
            Player& cp = m_players[chainTarget-1];
            log("铁索连环：玩家" + std::to_string(chainTarget) + " 受到连锁伤害1点！");
            cp.hp -= 1;
            cp.damage_taken += 1;
            if (cp.chained_with != 0xFF) {
                cp.chained_with = 0xFF;  // 断开双方的连锁
            }
            // 检查链接受害者是否濒死
            if (cp.hp <= 0) {
                while (cp.hp <= 0 && !cp.hand.empty()) {
                    bool ate = false;
                    for (auto it = cp.hand.begin(); it != cp.hand.end(); ++it) {
                        if (cardType(*it) == 'P') {
                            m_discardPile.push_back(*it); cp.hand.erase(it); cp.hp++;
                            ate = true;
                            break;
                        }
                    }
                    if (!ate) break;
                }
                if (cp.hp <= 0) playerDie(from, chainTarget);
            }
        }
    }

    // 脆皮猪-脆皮：受伤害后摸牌
    if (isCuipi(p.character) && p.skill_draws < 2) {
        drawCard(to, 1);
        p.skill_draws++;
        log("脆皮猪受到伤害，摸1张牌");
    }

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
    onPlayerDying(killer, dead);
    Player& d = m_players[dead-1];
    if (killer > 0) m_players[killer-1].accumKills++;
    d.alive = false;
    log("玩家" + std::to_string(dead) + " 阵亡！");
    // 断开铁索连环
    if (d.chained_with != 0xFF) {
        unsigned char chainPartner = d.chained_with;
        if (chainPartner <= (unsigned char)m_n) {
            m_players[chainPartner-1].chained_with = 0xFF;
        }
        d.chained_with = 0xFF;
    }
    for (auto c : d.hand) m_discardPile.push_back(c);
    d.hand.clear();
    if (d.weapon  != 0xFF) { m_discardPile.push_back(d.weapon);  d.weapon  = 0xFF; }
    if (d.armor   != 0xFF) { m_discardPile.push_back(d.armor);   d.armor   = 0xFF; }
    if (d.mount_p1!= 0xFF) { m_discardPile.push_back(d.mount_p1);d.mount_p1= 0xFF; }
    if (d.mount_m1!= 0xFF) { m_discardPile.push_back(d.mount_m1);d.mount_m1= 0xFF; }
    if (d.delayed != 0xFF) { m_discardPile.push_back(d.delayed); d.delayed = 0xFF; }
    d.kill_used = 0;
    d.wine_buff = false;
    d.is_loyal = d.is_rebel = d.is_anti_mp = false;

    if (d.identity == ID_FP && killer > 0) { drawCard(killer, 3); log("杀手" + std::to_string(killer) + " 摸3张牌（反猪奖励）"); }
    if (d.identity == ID_ZP && killer == 1) {
        Player& mp = m_players[0];
        for (auto c : mp.hand) m_discardPile.push_back(c);
        mp.hand.clear();
        if (mp.weapon  !=0xFF) { m_discardPile.push_back(mp.weapon);  mp.weapon  =0xFF; }
        if (mp.armor   !=0xFF) { m_discardPile.push_back(mp.armor);   mp.armor   =0xFF; }
        if (mp.mount_p1!=0xFF) { m_discardPile.push_back(mp.mount_p1); mp.mount_p1=0xFF; }
        if (mp.mount_m1!=0xFF) { m_discardPile.push_back(mp.mount_m1); mp.mount_m1=0xFF; }
        if (mp.delayed !=0xFF) { m_discardPile.push_back(mp.delayed);  mp.delayed =0xFF; }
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
        // 团队模式：AOE 不伤队友
        if (g_app->mode == MODE_TEAM_BATTLE) {
            Team ct = g_app->teamBattle.playerTeam(caster);
            Team tt = g_app->teamBattle.playerTeam(i);
            if (ct == tt) continue;
        }
        // 无懈可击 (帮被指定者抵消)
        if (useWuxie(caster, i, true)) continue;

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
        m_discardPile.push_back(m_players[target-1].delayed);
        log("玩家" + std::to_string(target) + " 判定区已有牌，覆盖");
    }
    m_players[target-1].delayed = cardId;
    log("玩家" + std::to_string(target) + " 被贴了" + cardName(cardId));
}

bool GameEngine::checkDelayed(int pid) {
    Player& p = m_players[pid-1];
    if (p.delayed == 0xFF) { DBG("checkDelayed: no delayed trap"); return false; }
    DBG("checkDelayed: has delayed trap");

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
            placeDelayed(next, dc);  // 闪电传递，不弃
        }
    } else if (cardType(dc) == 'U') { // 兵粮寸断
        unsigned char judge = drawOne();
        log("玩家" + std::to_string(pid) + " 兵粮寸断判定:" + cardName(judge));
        m_discardPile.push_back(judge);  // 判定牌进弃牌堆
        m_discardPile.push_back(dc);     // 兵粮寸断进弃牌堆
        if (cardSuit(judge) != SUIT_CLUB) {
            log("判定非梅花！跳过摸牌阶段");
            return true;
        }
        log("判定梅花，兵粮寸断失效");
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
    } else { // 防具 (包括木牛流马/宝物)
        if (p.armor != 0xFF) {
            log("玩家" + std::to_string(pid) + " 更换防具:" + cardName(p.armor) + " \xe2\x86\x92 " + def.name);
            m_discardPile.push_back(p.armor);
        }
        p.armor = cardId;
        // 白银狮子: 装备时回复1体力
        if (strcmp(def.name, "白银狮子") == 0) {
            if (p.hp < p.maxHp) {
                p.hp++;
                log("白银狮子效果：玩家" + std::to_string(pid) + " 回复1点体力，HP:" + std::to_string(p.hp));
            }
        }
    }
}

// ==================== 出牌 ====================
ActionInfo GameEngine::playKill(int pid, unsigned char cardId) {
    ActionInfo ai; ai.from = pid; ai.card = cardId;
    Player& p = m_players[pid-1];
    auto restoreCard = [&]() { p.hand.push_front(cardId); };
    if (p.flipped) { restoreCard(); return ActionInfo(); }  // 困困猪翻面不能出杀
    int tar = findTarget(pid);
    if (!tar) { restoreCard(); return ActionInfo(); }
    // 团队模式最后防线：目标必须是敌对队伍
    if (g_app->mode == MODE_TEAM_BATTLE && g_app->teamBattle.playerTeam(tar) == g_app->teamBattle.playerTeam(pid))
        { restoreCard(); return ActionInfo(); }
    if (onTargeting(pid, tar, cardId)) { m_discardPile.push_back(cardId); return ActionInfo(); }
    const Player& tp = m_players[tar-1];
    if (tp.flipped && isKunkun(tp.character)) { restoreCard(); return ActionInfo(); }
    int wpRange = (p.weapon != 0xFF) ? cardDef(p.weapon).range : 1;
    if (tar && distance(pid, tar) > wpRange) {
        // 距离不足，尝试找一个范围内的目标（排除队友）
        int alt = 0;
        for (int i = nextAlive(pid); i != pid; i = nextAlive(i)) {
            if (distance(pid, i) > wpRange) continue;
            if (g_app->mode == MODE_TEAM_BATTLE && g_app->teamBattle.playerTeam(i) == g_app->teamBattle.playerTeam(pid))
                continue;
            alt = i; break;
        }
        if (!alt) { ai.type = ActionInfo::NONE; restoreCard(); return ai; } // 杀不了
        tar = alt;
    }
    if (!tar) { ai.type = ActionInfo::NONE; restoreCard(); return ai; }

    ai.type = ActionInfo::KILL; ai.to = tar;
    ai.msg = "玩家" + std::to_string(pid) + " 对 玩家" + std::to_string(tar) + " 使用杀！";
    log(ai.msg);

    // 检查闪 (考虑青釭剑无视防具)
    bool ignoreArmor = (p.weapon != 0xFF && strcmp(cardName(p.weapon), "青釭剑") == 0);

    // 朱雀羽扇: 火杀不可闪避
    bool skipDodgeCheck = (p.weapon != 0xFF && strcmp(cardName(p.weapon), "朱雀羽扇") == 0 &&
                           cardIsFire(cardId));

    // 寒冰剑: 出杀前可弃2张牌，目标不能出闪
    if (!skipDodgeCheck && p.weapon != 0xFF && strcmp(cardName(p.weapon), "寒冰剑") == 0) {
        if ((int)p.hand.size() >= 2) {
            for (int k = 0; k < 2; k++) {
                m_discardPile.push_back(p.hand.front());
                p.hand.pop_front();
            }
            skipDodgeCheck = true;
            log("寒冰剑效果：玩家" + std::to_string(pid) + " 弃2张牌，目标不可闪避");
        }
    }

    // 防具检查 (青釭剑无视)
    bool armorBlocked = false;
    bool isFireDmg = cardIsFire(cardId);  // 火杀对藤甲额外伤害
    if (!ignoreArmor && m_players[tar-1].armor != 0xFF) {
        const char* armorName = cardName(m_players[tar-1].armor);

        // 藤甲: 普通杀自动闪避，火杀伤害+1
        if (strcmp(armorName, "藤甲") == 0) {
            if (!isFireDmg) {
                log("藤甲效果：玩家" + std::to_string(tar) + " 自动闪避普通杀！");
                armorBlocked = true;
            }
        }
        // 仁王盾: 黑色杀无效
        else if (strcmp(armorName, "仁王盾") == 0 && cardIsBlack(cardId)) {
            log("仁王盾效果：黑色杀无效，玩家" + std::to_string(tar) + " 自动闪避！");
            armorBlocked = true;
        }
        // 八卦阵
        else if (!armorBlocked && strcmp(armorName, "八卦阵") == 0) {
            unsigned char judge = drawOne();
            m_discardPile.push_back(judge);
            if (cardSuit(judge) == SUIT_HEART || cardSuit(judge) == SUIT_DIAMOND) {
                log("玩家" + std::to_string(tar) + " 八卦阵判定红牌，自动闪避！");
                armorBlocked = true;
            }
        }
    }

    // 尝试出闪 (如果未被防具阻挡且不可跳过)
    bool dodged = false;
    if (!armorBlocked && !skipDodgeCheck) {
        auto it = std::find_if(m_players[tar-1].hand.begin(), m_players[tar-1].hand.end(),
                               [](unsigned char c){ return cardType(c) == 'D'; });
        if (it != m_players[tar-1].hand.end()) {
            m_discardPile.push_back(*it); m_players[tar-1].hand.erase(it);
            log("玩家" + std::to_string(tar) + " 使用闪抵消！");
            dodged = true;
        }
    }

    // 造成伤害
    if (!armorBlocked && !dodged) {
        int dmg = 1;

        // 酒 buff: 伤害+1
        if (p.wine_buff) {
            dmg += 1;
            p.wine_buff = false;
            log("酒效果：玩家" + std::to_string(pid) + " 的杀伤害+1");
        }

        // 古锭刀: 目标手牌为空时伤害+1
        if (p.weapon != 0xFF && strcmp(cardName(p.weapon), "古锭刀") == 0 &&
            m_players[tar-1].hand.empty()) {
            dmg += 1;
            log("古锭刀效果：目标空手牌，伤害+1");
        }

        // 藤甲 vs 火杀: 伤害+1
        if (isFireDmg && m_players[tar-1].armor != 0xFF &&
            strcmp(cardName(m_players[tar-1].armor), "藤甲") == 0) {
            dmg += 1;
            log("藤甲遇火杀，伤害+1！");
        }

        onBeforeDamage(pid, tar, dmg);
        takeDamage(pid, tar, dmg);
        onAfterDamage(pid, tar, dmg);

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
        // 雌雄双股剑
        if (p.weapon != 0xFF && strcmp(cardName(p.weapon), "雌雄双股剑") == 0) {
            if (!m_players[tar-1].hand.empty()) {
                int ri = rand() % m_players[tar-1].hand.size();
                auto hit = m_players[tar-1].hand.begin(); std::advance(hit, ri);
                m_discardPile.push_back(*hit); m_players[tar-1].hand.erase(hit);
                log("雌雄双股剑效果：玩家" + std::to_string(tar) + " 弃1牌");
            }
        }
    }
    m_discardPile.push_back(cardId);
    return ai;
}

// AI指定目标的杀（不重新选目标，团战用）
ActionInfo GameEngine::playKillTargeted(int pid, unsigned char cardId, int tar) {
    ActionInfo ai; ai.from = pid; ai.card = cardId;
    Player& p = m_players[pid-1];
    auto restoreCard = [&]() { p.hand.push_front(cardId); };
    if (p.flipped || tar <= 0 || tar > m_n || !isAlive(tar) || tar == pid) { restoreCard(); return ActionInfo(); }
    if (onTargeting(pid, tar, cardId)) { m_discardPile.push_back(cardId); return ActionInfo(); }
    const Player& tp = m_players[tar-1];
    if (tp.flipped && isKunkun(tp.character)) { restoreCard(); return ActionInfo(); }

    ai.type = ActionInfo::KILL; ai.to = tar;
    ai.msg = "玩家" + std::to_string(pid) + " 对 玩家" + std::to_string(tar) + " 使用杀！";
    log(ai.msg);

    bool ignoreArmor = (p.weapon != 0xFF && strcmp(cardName(p.weapon), "青釭剑") == 0);

    // 朱雀羽扇: 火杀不可闪避
    bool skipDodgeCheck = (p.weapon != 0xFF && strcmp(cardName(p.weapon), "朱雀羽扇") == 0 &&
                           cardIsFire(cardId));

    // 寒冰剑
    if (!skipDodgeCheck && p.weapon != 0xFF && strcmp(cardName(p.weapon), "寒冰剑") == 0) {
        if ((int)p.hand.size() >= 2) {
            for (int k = 0; k < 2; k++) {
                m_discardPile.push_back(p.hand.front());
                p.hand.pop_front();
            }
            skipDodgeCheck = true;
            log("寒冰剑效果：玩家" + std::to_string(pid) + " 弃2张牌，目标不可闪避");
        }
    }

    // 防具检查
    bool armorBlocked = false;
    bool isFireDmg = cardIsFire(cardId);
    if (!ignoreArmor && m_players[tar-1].armor != 0xFF) {
        const char* armorName = cardName(m_players[tar-1].armor);
        if (strcmp(armorName, "藤甲") == 0) {
            if (!isFireDmg) {
                log("藤甲效果：玩家" + std::to_string(tar) + " 自动闪避普通杀！");
                armorBlocked = true;
            }
        } else if (strcmp(armorName, "仁王盾") == 0 && cardIsBlack(cardId)) {
            log("仁王盾效果：黑色杀无效，玩家" + std::to_string(tar) + " 自动闪避！");
            armorBlocked = true;
        } else if (strcmp(armorName, "八卦阵") == 0) {
            unsigned char judge = drawOne();
            m_discardPile.push_back(judge);
            if (cardSuit(judge) == SUIT_HEART || cardSuit(judge) == SUIT_DIAMOND) {
                log("玩家" + std::to_string(tar) + " 八卦阵判定红牌，自动闪避！");
                armorBlocked = true;
            }
        }
    }

    // 出闪
    bool dodged = false;
    if (!armorBlocked && !skipDodgeCheck) {
        auto it = std::find_if(m_players[tar-1].hand.begin(), m_players[tar-1].hand.end(),
                               [](unsigned char c){ return cardType(c) == 'D'; });
        if (it != m_players[tar-1].hand.end()) {
            m_discardPile.push_back(*it); m_players[tar-1].hand.erase(it);
            log("玩家" + std::to_string(tar) + " 使用闪抵消！");
            dodged = true;
        }
    }

    // 伤害
    if (!armorBlocked && !dodged) {
        int dmg = 1;
        if (p.wine_buff) {
            dmg += 1;
            p.wine_buff = false;
            log("酒效果：玩家" + std::to_string(pid) + " 的杀伤害+1");
        }
        if (p.weapon != 0xFF && strcmp(cardName(p.weapon), "古锭刀") == 0 &&
            m_players[tar-1].hand.empty()) {
            dmg += 1;
            log("古锭刀效果：目标空手牌，伤害+1");
        }
        if (isFireDmg && m_players[tar-1].armor != 0xFF &&
            strcmp(cardName(m_players[tar-1].armor), "藤甲") == 0) {
            dmg += 1;
            log("藤甲遇火杀，伤害+1！");
        }
        onBeforeDamage(pid, tar, dmg);
        takeDamage(pid, tar, dmg);
        onAfterDamage(pid, tar, dmg);
        if (p.weapon != 0xFF && strcmp(cardName(p.weapon), "麒麟弓") == 0) {
            if (m_players[tar-1].mount_p1 != 0xFF) {
                m_discardPile.push_back(m_players[tar-1].mount_p1);
                m_players[tar-1].mount_p1 = 0xFF;
            } else if (m_players[tar-1].mount_m1 != 0xFF) {
                m_discardPile.push_back(m_players[tar-1].mount_m1);
                m_players[tar-1].mount_m1 = 0xFF;
            }
        }
        if (p.weapon != 0xFF && strcmp(cardName(p.weapon), "雌雄双股剑") == 0 && !m_players[tar-1].hand.empty()) {
            int ri = rand() % m_players[tar-1].hand.size();
            auto hit = m_players[tar-1].hand.begin(); std::advance(hit, ri);
            m_discardPile.push_back(*hit); m_players[tar-1].hand.erase(hit);
            log("雌雄双股剑效果：玩家" + std::to_string(tar) + " 弃1牌");
        }
    }
    m_discardPile.push_back(cardId);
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
    { char buf[128]; snprintf(buf, sizeof(buf), "playOneCard: pid=%d card=%s", pid, cardName(cardId)); DBG(buf); }
    ai.card = cardId;
    p.accumCards++;
    char ct = cardType(cardId);
    bool used = true;
    bool staysInPlay = false;

    if (ct == 'P') {
        if (p.hp < p.maxHp) {
            int healAmt = 1;
            if (isTianyu(p.character) && p.first_peach) {
                healAmt = 2;
                p.first_peach = false;
                log("真香！桃回复体力+1");
            }
            onHeal(pid, healAmt);
            p.hp = (std::min)(p.hp + healAmt, p.maxHp);
            ai.type = ActionInfo::HEAL; ai.to = pid;
            ai.msg = "玩家" + std::to_string(pid) + " 使用桃，HP:" + std::to_string(p.hp);
            log(ai.msg);
        } else { used = false; }
    }
    else if (ct == 'E') { return playEquipment(pid, cardId); }
    else if (ct == 'K') {
        // 羽球猪-扣杀：♦当杀，不可闪避
        if (isYuqiu(p.character) && cardSuit(cardId) == SUIT_DIAMOND) {
            p.kousha_undodge = true;
        }
        // 饿饿猪-干饭：桃当杀
        if (isEe(p.character) && cardType(cardId) == 'P') {
            p.kousha_heal = true;
        }
        bool canKill = (p.weapon != 0xFF && strcmp(cardName(p.weapon), "诸葛连弩") == 0) || p.kill_used < 1;
        if (canKill) {
            p.kill_used++;
            return playKill(pid, cardId);
        } else { used = false; }
    }
    else if (ct == 'F') {
        int tar = findTarget(pid);
        if (tar && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar) != g_app->teamBattle.playerTeam(pid))) {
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
        if (tar && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar) != g_app->teamBattle.playerTeam(pid))) {
            ai.type = ActionInfo::DISMANTLE; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 使用过河拆桥！";
            dismantle(pid, tar); } else { used = false; }
    }
    else if (ct == 'S') {
        int tar = findTarget(pid);
        if (tar && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar) != g_app->teamBattle.playerTeam(pid))) {
            ai.type = ActionInfo::STEAL; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 使用顺手牵羊！";
            stealCard(pid, tar); } else { used = false; }
    }
    else if (ct == 'C') { ai.type = ActionInfo::DRAW; ai.to = pid; createCards(pid); }
    else if (ct == 'Y') { ai.type = ActionInfo::GARDEN; ai.to = 0; garden(pid); }
    else if (ct == 'B') {
        int tar = findTarget(pid);
        if (tar && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar) != g_app->teamBattle.playerTeam(pid))) {
            ai.type = ActionInfo::DUEL; ai.to = tar; borrowKnife(pid);
        } else { used = false; }
    }
    else if (ct == 'Z') { // 酒: 下张杀伤害+1
        p.wine_buff = true;
        ai.type = ActionInfo::HEAL; ai.to = pid;  // self-buff
        ai.msg = "玩家" + std::to_string(pid) + " 使用酒，下张杀伤害+1";
        log(ai.msg);
    }
    else if (ct == 'R') { // 火攻: 目标展示手牌弃同花色牌
        int tar = findTarget(pid);
        if (tar && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar) != g_app->teamBattle.playerTeam(pid))) {
            ai.type = ActionInfo::DISMANTLE; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 对 玩家" + std::to_string(tar) + " 使用火攻！";
            log(ai.msg);
            // 简化: 随机选一个目标手牌中拥有的花色，弃掉该花色所有牌
            Player& tp = m_players[tar-1];
            if (!tp.hand.empty()) {
                // 统计目标手牌花色
                bool hasSuit[4] = {false, false, false, false};
                for (auto c : tp.hand) {
                    hasSuit[(int)cardSuit(c)] = true;
                }
                // 选一个存在的花色
                int chosenSuit = 0;
                int suitCount = 0;
                for (int s = 0; s < 4; s++) if (hasSuit[s]) suitCount++;
                if (suitCount > 0) {
                    int pick = rand() % suitCount;
                    for (int s = 0; s < 4; s++) {
                        if (hasSuit[s]) {
                            if (pick == 0) { chosenSuit = s; break; }
                            pick--;
                        }
                    }
                    // 弃掉该花色所有牌
                    int dropped = 0;
                    for (size_t i = 0; i < tp.hand.size(); ) {
                        if ((int)cardSuit(tp.hand[i]) == chosenSuit) {
                            m_discardPile.push_back(tp.hand[i]);
                            tp.hand.erase(tp.hand.begin() + i);
                            dropped++;
                        } else { i++; }
                    }
                    log("火攻：玩家" + std::to_string(tar) + " 展示手牌，弃" + std::to_string(dropped) + "张" + std::string(suitName((Suit)chosenSuit)) + "牌");
                }
            }
        } else { used = false; }
    }
    else if (ct == 'V') { // 铁索连环: 连锁两名玩家
        int tar1 = findTarget(pid);
        if (tar1 && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar1) != g_app->teamBattle.playerTeam(pid))) {
            // 找第二个目标
            int tar2 = 0;
            for (int i = 1; i <= m_n; i++) {
                if (i != pid && i != tar1 && isAlive(i)) {
                    if (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(i) != g_app->teamBattle.playerTeam(pid)) {
                        tar2 = i; break;
                    }
                }
            }
            if (tar2) {
                m_players[tar1-1].chained_with = (unsigned char)tar2;
                m_players[tar2-1].chained_with = (unsigned char)tar1;
                ai.type = ActionInfo::DISMANTLE; ai.to = tar1;
                ai.msg = "玩家" + std::to_string(pid) + " 用铁索连环连锁玩家" + std::to_string(tar1) + "和玩家" + std::to_string(tar2);
                log(ai.msg);
            } else { used = false; }
        } else { used = false; }
    }
    else if (ct == 'U') { // 兵粮寸断: 延时锦囊
        int tar = findTarget(pid);
        if (tar && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar) != g_app->teamBattle.playerTeam(pid))) {
            ai.type = ActionInfo::DELAYED; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 贴兵粮寸断→玩家" + std::to_string(tar);
            log(ai.msg); placeDelayed(tar, cardId); staysInPlay = true;
        } else { used = false; }
    }
    else if (ct == 'L') { int tar = findTarget(pid);
        if (tar && (g_app->mode != MODE_TEAM_BATTLE || g_app->teamBattle.playerTeam(tar) != g_app->teamBattle.playerTeam(pid))) {
            ai.type = ActionInfo::DELAYED; ai.to = tar;
            ai.msg = "玩家" + std::to_string(pid) + " 贴乐不思蜀→玩家" + std::to_string(tar);
            log(ai.msg); placeDelayed(tar, cardId); staysInPlay = true;
        } else { used = false; } }
    else if (ct == 'T') {
        ai.type = ActionInfo::DELAYED; ai.to = pid;
        ai.msg = "玩家" + std::to_string(pid) + " 使用闪电！";
        log(ai.msg); placeDelayed(pid, cardId); staysInPlay = true;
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
    else if (!staysInPlay) m_discardPile.push_back(cardId);
    return ai;
}

// ==================== 按 AI 决策出牌 ====================
ActionInfo GameEngine::executeCardDecision(int pid, unsigned char cardId, int target) {
    ActionInfo ai; ai.from = pid; ai.card = cardId;
    Player& p = m_players[pid-1];
    p.accumCards++;
    char ct = cardType(cardId);
    bool staysInPlay = false;

    // 团队模式：绝不操作队友（桃和装备除外）
    if (g_app->mode == MODE_TEAM_BATTLE && target > 0 && ct != 'P' && ct != 'E') {
        Team myTeam = g_app->teamBattle.playerTeam(pid);
        Team tgtTeam = g_app->teamBattle.playerTeam(target);
        if (tgtTeam == myTeam) {
            // 重新找对手
            int newTar = findTarget(pid);
            if (newTar > 0) target = newTar;
            else return ActionInfo();  // 没有对手
        }
    }

    if (ct == 'P') {
        p.hp++;
        ai.type = ActionInfo::HEAL; ai.to = pid;
        ai.msg = "玩家" + std::to_string(pid) + " 使用桃，HP:" + std::to_string(p.hp);
        log(ai.msg);
    }
    else if (ct == 'E') { return playEquipment(pid, cardId); }
    else if (ct == 'K') {
        p.kill_used++;
        // 团队模式：绝不杀队友
        if (g_app->mode == MODE_TEAM_BATTLE) {
            if (target > 0 && g_app->teamBattle.playerTeam(target) != g_app->teamBattle.playerTeam(pid))
                return playKillTargeted(pid, cardId, target);
            // 目标是队友，重新找对手
            int newTar = findTarget(pid);
            if (newTar > 0 && g_app->teamBattle.playerTeam(newTar) != g_app->teamBattle.playerTeam(pid))
                return playKillTargeted(pid, cardId, newTar);
            return ActionInfo();  // 没有合法目标
        }
        if (target > 0 && target <= m_n && isAlive(target) && target != pid)
            return playKillTargeted(pid, cardId, target);
        else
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
    else if (ct == 'Z') {
        p.wine_buff = true;
        ai.type = ActionInfo::HEAL; ai.to = pid;
        ai.msg = "玩家" + std::to_string(pid) + " 使用酒，下张杀伤害+1";
        log(ai.msg);
    }
    else if (ct == 'R') {
        ai.type = ActionInfo::DISMANTLE; ai.to = target;
        ai.msg = "玩家" + std::to_string(pid) + " 对 玩家" + std::to_string(target) + " 使用火攻！";
        log(ai.msg);
        Player& tp = m_players[target-1];
        if (!tp.hand.empty()) {
            bool hasSuit[4] = {false, false, false, false};
            for (auto c : tp.hand) hasSuit[(int)cardSuit(c)] = true;
            int chosenSuit = 0;
            int suitCount = 0;
            for (int s = 0; s < 4; s++) if (hasSuit[s]) suitCount++;
            if (suitCount > 0) {
                int pick = rand() % suitCount;
                for (int s = 0; s < 4; s++) {
                    if (hasSuit[s]) {
                        if (pick == 0) { chosenSuit = s; break; }
                        pick--;
                    }
                }
                int dropped = 0;
                for (size_t i = 0; i < tp.hand.size(); ) {
                    if ((int)cardSuit(tp.hand[i]) == chosenSuit) {
                        m_discardPile.push_back(tp.hand[i]);
                        tp.hand.erase(tp.hand.begin() + i);
                        dropped++;
                    } else { i++; }
                }
                log("火攻：玩家" + std::to_string(target) + " 弃" + std::to_string(dropped) + "张" + std::string(suitName((Suit)chosenSuit)) + "牌");
            }
        }
    }
    else if (ct == 'V') {
        // 铁索连环: 连锁两名玩家
        int tar2 = 0;
        for (int i = 1; i <= m_n; i++) {
            if (i != pid && i != target && isAlive(i)) {
                tar2 = i; break;
            }
        }
        if (tar2) {
            m_players[target-1].chained_with = (unsigned char)tar2;
            m_players[tar2-1].chained_with = (unsigned char)target;
            ai.type = ActionInfo::DISMANTLE; ai.to = target;
            ai.msg = "玩家" + std::to_string(pid) + " 用铁索连环连锁玩家" + std::to_string(target) + "和玩家" + std::to_string(tar2);
            log(ai.msg);
        }
    }
    else if (ct == 'U') {
        ai.type = ActionInfo::DELAYED; ai.to = target;
        ai.msg = "玩家" + std::to_string(pid) + " 贴兵粮寸断→玩家" + std::to_string(target);
        log(ai.msg); placeDelayed(target, cardId); staysInPlay = true;
    }
    else if (ct == 'L') {
        ai.type = ActionInfo::DELAYED; ai.to = target;
        ai.msg = "玩家" + std::to_string(pid) + " 贴乐不思蜀→玩家" + std::to_string(target);
        log(ai.msg); placeDelayed(target, cardId); staysInPlay = true;
    }
    else if (ct == 'T') {
        ai.type = ActionInfo::DELAYED; ai.to = pid;
        ai.msg = "玩家" + std::to_string(pid) + " 使用闪电！";
        log(ai.msg); placeDelayed(pid, cardId); staysInPlay = true;
    }
    else if (ct == 'H') {
        ai.type = ActionInfo::DRAW; ai.to = 0;
        ai.msg = "玩家" + std::to_string(pid) + " 使用五谷丰登，全体摸牌";
        log(ai.msg);
        int alive = 0;
        for (int i = 1; i <= m_n; i++) if (isAlive(i)) alive++;
        for (int i = 1; i <= m_n; i++) if (isAlive(i)) drawCard(i, 1);
    }

    if (!staysInPlay) m_discardPile.push_back(cardId);
    return ai;
}

// ==================== AI Fallback 方法 ====================
int GameEngine::findTargetFallback(int pid) {
    return findTarget(pid);
}

bool GameEngine::useWuxieFallback(int decider, int target, bool help) {
    const Player& p = m_players[decider-1];

    // 团队模式：按队伍判定
    if (g_app->mode == MODE_TEAM_BATTLE) {
        Team dt = g_app->teamBattle.playerTeam(decider);
        Team tt = g_app->teamBattle.playerTeam(target);
        return help ? (dt == tt) : (dt != tt);
    }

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
        onTurnStart(m_currentPlayer);
        m_drawCount = 2;
        m_turnFirstStep = true;
        ActionInfo ai; ai.type = ActionInfo::TURN_START; ai.from = m_currentPlayer;
        ai.msg = "========== 玩家" + std::to_string(m_currentPlayer) + " 回合开始 ==========";
        log(ai.msg);
        return ai;
    }

    if (m_phase == PHASE_DRAW) {
        DBG("step: PHASE_DRAW entry");
        (void)onDrawPhase(m_currentPlayer, m_drawCount);
        DBG("step: after onDrawPhase");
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
        DBG("step: draws done, checking delayed");
        if (checkDelayed(m_currentPlayer)) {
            m_phase = PHASE_END;
            DBG("step: delayed -> PHASE_END");
            return {};
        }
        DBG("step: no delayed, goto PHASE_PLAY");
        m_phase = PHASE_PLAY;
        m_handIdx = 0;
        m_players[m_currentPlayer-1].kill_used = 0;
        onPlayPhase(m_currentPlayer);
    }

    if (m_phase == PHASE_PLAY) {
        Player& p = m_players[m_currentPlayer-1];

        if (m_brain) {
            // 新 AI 路径：每次 step() 问 AI 一个决策
            if (m_aiPlan.empty() && !p.hand.empty()) {
                DBG("step: calling planTurn");
                m_aiPlan = m_brain->planTurn(*this, m_currentPlayer);
                DBG("step: planTurn returned");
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
                    log("[AI] 玩家" + std::to_string(m_currentPlayer) + "(" + charName(m_players[m_currentPlayer-1].character) + ") 使用 " + std::string(cardName(d.card)) + " → 玩家" + std::to_string(d.target));
                    ActionInfo ai = executeCardDecision(m_currentPlayer, d.card, d.target);
                    if (ai.type == ActionInfo::NONE)
                        m_phase = PHASE_END;
                    return ai;
                }
                m_phase = PHASE_END;
                return {};
            }
            m_phase = PHASE_END;
        } else {
            // 旧 AI 路径（向后兼容，无 AIBrain 时使用）
            if (m_handIdx < (int)p.hand.size()) {
                m_handIdx++;
                DBG("oldAI: playOneCard");
                ActionInfo ai = playOneCard(m_currentPlayer);
                DBG("oldAI: playOneCard returned");
                return ai;
            }
            DBG("oldAI: hand done, goto PHASE_END");
            m_phase = PHASE_END;
        }
    }

    if (m_phase == PHASE_END) {
        onTurnEnd(m_currentPlayer);
        // 手牌上限 = 当前体力 + 木牛流马(+1)，多的弃掉
        Player& cp = m_players[m_currentPlayer-1];
        int handLimit = cp.hp;
        if (cp.armor != 0xFF && strcmp(cardName(cp.armor), "木牛流马") == 0) {
            handLimit += 1;
        }
        if (cp.alive && cp.hp > 0 && (int)cp.hand.size() > handLimit) {
            int drop = (int)cp.hand.size() - handLimit;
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
        int prevPlayer = m_currentPlayer;
        m_currentPlayer = nextAlive(m_currentPlayer);
        if (m_currentPlayer <= prevPlayer) {  // wrapped around
            m_round++;
            onRoundStart();
            checkRoundLimit();
        }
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
    m_players.clear(); m_cardPile.clear(); m_discardPile.clear(); m_log.clear();
    m_aiPlan.clear();
    m_gameOver = false; m_gameResult = "";
    m_currentPlayer = 1;
    m_round = 1;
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

    // 随机分配角色
    for (int i = 0; i < m_n; i++) {
        m_players[i].character = (PigCharacter)(1 + rand() % 12); // CHAR_CUIPI(1) ~ CHAR_DAGONG(12)
    }
    // 根据角色设定体力
    for (auto& p : m_players) {
        int baseHp = charBaseHp(p.character);
        if (p.identity == ID_MP) baseHp++; // 主公+1
        p.hp = baseHp;
        p.maxHp = baseHp;
    }

    // 构建牌堆 (162张自定义牌组)
    buildDeck();

    // 初始手牌（早八猪少摸1张）
    for (auto& p : m_players) {
        int drawN = (p.character == CHAR_ZAOBA) ? 3 : 4;  // 早八猪少摸1张
        for (int i = 0; i < drawN; i++)
            p.hand.push_back(drawOne());
    }
    onRoundStart();

    // 创建 AI（如果还没有）
    if (!m_brain) m_brain = new AIBrain();

    log("游戏初始化完成！玩家数：" + std::to_string(m_n));
    log("1号为主猪，牌堆162张(自定义牌组)");
    int total = countAllCards();
    log("牌总数验证：" + std::to_string(total) + "/162");
}

// ==================== 技能钩子实现 ====================
void GameEngine::onRoundStart() {
    for (auto& p : m_players) {
        p.round_start_draw = false;
        p.shijiahao_used = false;
    }
}

void GameEngine::onTurnStart(int pid) {
    Player& p = m_players[pid-1];
    p.damage_dealt = 0;
    p.damage_taken = 0;
    p.skill_draws = 0;
    p.first_peach = true;
    p.cannot_kill = false;
    p.baofojiao_used = false;
    p.jiaxin_used = false;
    p.qingjia_used = false;
    p.kousha_heal = false;
    p.kousha_undodge = false;
    p.turn_count++;

    // 统计数据
    p.accumRounds++;

    // 导员猪-收到：每轮摸1张
    if (isDaoyuan(p.character) && !p.round_start_draw) {
        drawCard(pid, 1);
        p.round_start_draw = true;
        log("收到！导员猪摸1张牌");
    }

    // 困困猪-困了：翻面
    if (isKunkun(p.character) && !p.flipped) {
        p.flipped = true;
        log("困困猪翻面：别吵，再睡五分钟");
    }

    // 饿饿猪-好饿：掉1血摸2牌
    if (isEe(p.character)) {
        p.hp--;
        drawCard(pid, 2);
        log("又饿了...饿饿猪失去1点体力，摸2张牌");
        if (p.hp <= 0) {
            // 濒死自救（找桃吃）
            while (p.hp <= 0 && !p.hand.empty()) {
                bool ate = false;
                for (size_t i = 0; i < p.hand.size(); i++) {
                    if (cardType(p.hand[i]) == 'P') {
                        m_discardPile.push_back(p.hand[i]);
                        p.hand.erase(p.hand.begin() + i);
                        p.hp++;
                        ate = true;
                        log("饿饿猪自救，使用桃回复1点体力");
                        break;
                    }
                }
                if (!ate) break;  // 没桃了，退出
            }
            if (p.hp <= 0) playerDie(0, pid);
        }
        if (m_gameOver) return;
    }
}

bool GameEngine::onDrawPhase(int pid, int& drawCount) {
    Player& p = m_players[pid-1];

    // 期末猪-抱佛脚
    if (isQimo(p.character) && !p.baofojiao_used) {
        int lost = p.maxHp - p.hp;
        drawCount = lost + 1;
        p.baofojiao_used = true;
        log("期末猪抱佛脚，摸" + std::to_string(drawCount) + "张牌");
    }

    // 打工猪-加班：跳过摸牌，改为从高体力者偷牌
    if (isDagong(p.character)) {
        log("打工猪加班：跳过摸牌，从高体力者获取手牌");
        for (int i = 1; i <= m_n; i++) {
            Player& op = m_players[i-1];
            if (i != pid && op.alive && op.hp > p.hp && !op.hand.empty()) {
                int ri = rand() % op.hand.size();
                unsigned char sc = op.hand[ri];
                op.hand.erase(op.hand.begin() + ri);
                p.hand.push_back(sc);
                log("打工猪从玩家" + std::to_string(i) + "获取1张牌");
            }
        }
        return true; // 跳过正常摸牌
    }

    return false;
}

void GameEngine::onPlayPhase(int pid) {
    // Active skill usage is handled by AI — this is a placeholder for future manual play
    (void)pid;
}

bool GameEngine::onTargeting(int from, int to, unsigned char cardId) {
    (void)from;
    const Player& tp = m_players[to-1];

    // 嘉豪猪-是嘉豪：每轮1次，被指定为目标时展示牌堆顶，若♥则无效
    if (isJiahao(tp.character) && !tp.shijiahao_used) {
        if (m_cardPile.empty()) buildDeck();
        unsigned char top = m_cardPile.front();
        m_cardPile.pop_front();
        m_discardPile.push_back(top);
        m_players[to-1].shijiahao_used = true;
        if (cardSuit(top) == SUIT_HEART) {
            log("是嘉豪！展示" + std::string(cardName(top)) + "（♥），此牌无效");
            return true;
        }
        log("是嘉豪：展示" + std::string(cardName(top)) + "，不是红桃");
    }

    // 嘉欣猪-不是嘉豪：如果场上存在嘉豪猪，也获得是嘉豪能力
    if (isJiaxin(tp.character) && !tp.shijiahao_used) {
        bool jiahaoInPlay = false;
        for (const auto& pl : m_players)
            if (pl.alive && isJiahao(pl.character)) { jiahaoInPlay = true; break; }
        if (jiahaoInPlay) {
            if (m_cardPile.empty()) buildDeck();
            unsigned char top = m_cardPile.front();
            m_cardPile.pop_front();
            m_discardPile.push_back(top);
            m_players[to-1].shijiahao_used = true;
            if (cardSuit(top) == SUIT_HEART) {
                log("不是嘉豪（继承）：展示♥，此牌无效");
                return true;
            }
        }
    }

    // 困困猪-惊醒：被锦囊指定时，可弃基本牌免疫并翻回
    if (isKunkun(tp.character) && tp.flipped) {
        char ct = cardType(cardId);
        if (ct == 'F' || ct == 'G' || ct == 'S' || ct == 'N' || ct == 'W' ||
            ct == 'C' || ct == 'Y' || ct == 'B' || ct == 'H') {
            // 锦囊牌 — 检查是否有基本牌可弃
            for (size_t i = 0; i < tp.hand.size(); i++) {
                char hct = cardType(tp.hand[i]);
                if (hct == 'K' || hct == 'D' || hct == 'P') {
                    m_discardPile.push_back(tp.hand[i]);
                    m_players[to-1].hand.erase(m_players[to-1].hand.begin() + i);
                    m_players[to-1].flipped = false;
                    log("困困猪惊醒！弃置基本牌，免疫锦囊，翻回正面");
                    return true;
                }
            }
        }
    }

    // 困困猪-困了：翻面时不能被指定为杀目标
    if (isKunkun(tp.character) && tp.flipped && cardType(cardId) == 'K') {
        log("困困猪正在睡觉，不能成为杀的目标");
        return true;
    }

    return false;
}

void GameEngine::onBeforeDamage(int from, int to, int& dmg) {
    const Player& fp = m_players[from-1];

    // 早八猪-早八：第2轮起每回合第一张杀伤害+1
    if (isZaoba(fp.character) && fp.turn_count >= 2 && fp.damage_dealt == 0) {
        dmg += 1;
        log("起床气！早八猪的杀伤害+1");
    }

    // 脆皮猪-脆皮：受到的伤害+1
    const Player& tp = m_players[to-1];
    if (isCuipi(tp.character)) {
        dmg += 1;
        log("脆皮猪一碰就碎，受到的伤害+1");
    }
}

void GameEngine::onAfterDamage(int from, int to, int dmg) {
    Player& fp = m_players[from-1];
    fp.damage_dealt++;
    fp.accumDamage += dmg;

    // 饿饿猪-干饭：若此杀为桃转化且造成伤害，回复1体力
    if (isEe(fp.character) && fp.kousha_heal) {
        fp.hp = (std::min)(fp.hp + 1, fp.maxHp);
        fp.kousha_heal = false;
        log("干饭！饿饿猪回复1点体力");
    }

    (void)to;
    (void)dmg;
}

void GameEngine::onPlayerDying(int killer, int dead) {
    const Player& dp = m_players[dead-1];

    // 脆皮猪-爆金币 (killer>0 防止闪电/饿死等无杀手来源时崩溃)
    if (killer > 0 && isCuipi(dp.character) && isAlive(killer)) {
        // 简化：随机选择 A（弃所有手牌+掉血）或 B（弃装备+翻面）
        int choice = rand() % 2;
        Player& kp = m_players[killer-1];
        if (choice == 0) {
            // A: 弃所有手牌 + 失去1体力
            while (!kp.hand.empty()) {
                m_discardPile.push_back(kp.hand.front());
                kp.hand.pop_front();
            }
            kp.hp = (std::max)(1, kp.hp - 1);
            log("脆皮猪爆金币！杀手选择弃所有手牌并失去1点体力");
        } else {
            // B: 弃所有装备 + 翻面
            if (kp.weapon  != 0xFF) { m_discardPile.push_back(kp.weapon);  kp.weapon  = 0xFF; }
            if (kp.armor   != 0xFF) { m_discardPile.push_back(kp.armor);   kp.armor   = 0xFF; }
            if (kp.mount_p1!= 0xFF) { m_discardPile.push_back(kp.mount_p1);kp.mount_p1= 0xFF; }
            if (kp.mount_m1!= 0xFF) { m_discardPile.push_back(kp.mount_m1);kp.mount_m1= 0xFF; }
            kp.flipped = true;
            log("脆皮猪爆金币！杀手选择弃所有装备并翻面");
        }
    }
}

void GameEngine::onTurnEnd(int pid) {
    Player& p = m_players[pid-1];

    // 清除酒buff (回合结束未使用则失效)
    if (p.wine_buff) {
        p.wine_buff = false;
    }

    // 期末猪-抱佛脚：弃置所有♣牌
    if (isQimo(p.character) && p.baofojiao_used) {
        for (size_t i = 0; i < p.hand.size(); ) {
            if (cardSuit(p.hand[i]) == SUIT_CLUB) {
                m_discardPile.push_back(p.hand[i]);
                p.hand.erase(p.hand.begin() + i);
                log("期末猪弃置♣牌");
            } else { i++; }
        }
    }

    // 期末猪-崩溃：多弃1张，若全弃则回血
    if (isQimo(p.character)) {
        if (!p.hand.empty()) {
            int ri = rand() % p.hand.size();
            m_discardPile.push_back(p.hand[ri]);
            p.hand.erase(p.hand.begin() + ri);
            log("崩溃！期末猪额外弃置1张牌");
            if (p.hand.empty()) {
                p.hp = (std::min)(p.hp + 1, p.maxHp);
                log("期末猪崩溃后回复1点体力");
            }
        }
    }

    // 羽球猪-下网：若未造成伤害，弃所有♦牌
    if (isYuqiu(p.character) && p.damage_dealt == 0) {
        for (size_t i = 0; i < p.hand.size(); ) {
            if (cardSuit(p.hand[i]) == SUIT_DIAMOND) {
                m_discardPile.push_back(p.hand[i]);
                p.hand.erase(p.hand.begin() + i);
                log("下网！羽球猪弃置♦牌");
            } else { i++; }
        }
    }

    // 打工猪-猝死：手牌>体力上限则掉血
    if (isDagong(p.character) && (int)p.hand.size() > p.maxHp) {
        p.hp--;
        log("打工猪猝死！失去1点体力");
        if (p.hp <= 0) {
            takeDamage(0, pid, 1);
        }
    }
}

void GameEngine::onDistanceCheck(int a, int b, int& dist) {
    // 团队模式：使用队伍对位距离
    if (g_app->mode == MODE_TEAM_BATTLE) {
        dist = g_app->teamBattle.teamDistance(a, b);
        // 导员猪仍然无视距离
        if (isDaoyuan(m_players[a-1].character)) dist = 1;
        return;
    }
    // 导员猪-收到：无视距离限制
    if (isDaoyuan(m_players[a-1].character)) {
        dist = 1;
    }
    (void)b;
}

void GameEngine::onHeal(int pid, int& amount) {
    // Future use
    (void)pid;
    (void)amount;
}

void GameEngine::resetTurnFlags(int pid) {
    Player& p = m_players[pid-1];
    p.kousha_heal = false;
    p.kousha_undodge = false;
    p.jiaxin_used = false;
    p.qingjia_used = false;
}

void GameEngine::resetRoundFlags() {
    for (auto& p : m_players) {
        p.shijiahao_used = false;
        p.round_start_draw = false;
    }
}
