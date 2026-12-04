#include "tests/test_harness.h"

#include <cstring>
#include <optional>
#include <string>

#include "core/cards.h"
#include "core/characters.h"
#include "core/game_engine.h"
#include "core/state_hash.h"

using namespace pig;

namespace {

CardId findCard(char type, int nth = 0, std::optional<Suit> suit = std::nullopt,
                std::optional<int> rank = std::nullopt, const char* exactName = nullptr) {
    int seen = 0;
    for (int i = 0; i < DECK_SIZE; ++i) {
        const CardId id = static_cast<CardId>(i);
        if (type != 0 && cardType(id) != type) continue;
        if (suit.has_value() && cardSuit(id) != *suit) continue;
        if (rank.has_value() && cardRank(id) != *rank) continue;
        if (exactName != nullptr && std::strcmp(cardName(id), exactName) != 0) continue;
        if (seen == nth) return id;
        seen++;
    }
    return kNoCard;
}

void moveToHand(GameState& st, CardId cid, PlayerId pid) {
    const CardLocation cur = st.zones.locationOf(cid);
    if (cur != CardLocation::hand(pid)) {
        (void)st.zones.moveCard(cid, cur, CardLocation::hand(pid));
    }
}

void clearHandToDiscard(GameState& st, PlayerId pid) {
    while (!st.zones.hand(pid).empty()) {
        const CardId c = st.zones.hand(pid).front();
        (void)st.zones.moveCard(c, CardLocation::hand(pid), CardLocation::discardPile());
    }
}

void testCharDefsAlignment() {
    // 验证 B-12 修复：CHAR_DEFS[0..12] 与 PigCharacter 枚举精确一一对应
    for (int i = 0; i < CHAR_COUNT; ++i) {
        const PigCharacter ch = static_cast<PigCharacter>(i);
        PIG_CHECK(CHAR_DEFS[i].id == ch, "CHAR_DEFS[" + std::to_string(i) + "] id alignment (B-12)");
        PIG_CHECK(std::strlen(CHAR_DEFS[i].name) > 0, "CHAR_DEFS name non-empty");
        PIG_CHECK(std::strlen(CHAR_DEFS[i].assetKey) > 0, "CHAR_DEFS assetKey non-empty");
    }
}

void testBingliangSkipsDrawNotPlay() {
    // 验证 B-06 修复：兵粮寸断判定非♣跳过摸牌阶段，但仍进入出牌阶段
    GameEngine e;
    MatchConfig cfg{};
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 11;
    cfg.useFixedCharacters = true;
    cfg.useFixedTeamOrder = true;
    cfg.fixedCharacters.fill(CHAR_NONE);
    e.initMatch(cfg);

    auto& st = e.mutableStateForTest();
    st.currentPlayer = 1;
    st.phase = TurnPhase::Start;
    const size_t handBefore = st.zones.hand(1).size();

    const CardId bingliang = findCard('U', 0);
    PIG_CHECK(st.zones.replaceSingleSlotCard(bingliang, st.zones.locationOf(bingliang),
                                             CardLocation::delayed(1, kDelayedSlotPrimary)), "place Bingliang");
    // 确保顶牌不是梅花
    while (!st.zones.drawPile().empty() && cardSuit(st.zones.drawPile().front()) == SUIT_CLUB) {
        const CardId top = st.zones.drawPile().front();
        (void)st.zones.moveCard(top, CardLocation::drawPile(), CardLocation::discardPile());
    }
    PIG_CHECK(!st.zones.drawPile().empty() && cardSuit(st.zones.drawPile().front()) != SUIT_CLUB,
              "top judge card is non-club");

    e.step(); // Start -> 判定兵粮寸断成功 -> 直接跳过 Draw 进入 Play
    PIG_CHECK(st.phase == TurnPhase::Play, "Bingliang skips Draw and enters Play (B-06)");
    PIG_CHECK(st.zones.hand(1).size() == handBefore, "Bingliang prevents drawing cards (B-06)");
    std::string err;
    PIG_CHECK(GameEngine::validateCardIntegrity(st, &err), "Bingliang card integrity: " + err);
}

void testDagongJiabanOnceAndCusiSingleLoseHp() {
    // 验证 B-05 & B-08 修复：打工猪「加班」仅触发一次并跳摸牌；「猝死」仅失去 1 体力不双重扣血
    GameEngine e;
    MatchConfig cfg{};
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 22;
    cfg.useFixedCharacters = true;
    cfg.useFixedTeamOrder = true;
    cfg.fixedCharacters.fill(CHAR_NONE);
    cfg.fixedCharacters[0] = CHAR_DAGONG;
    e.initMatch(cfg);

    auto& st = e.mutableStateForTest();
    st.currentPlayer = 1;
    st.phase = TurnPhase::Draw;
    st.drawPhaseEntered = false;
    st.pendingDraws = 2;
    st.player(1).hp = 2; // 其他 9 人均 4 血 > 2 血且各有 4 张手牌
    const size_t handBefore = st.zones.hand(1).size();
    const size_t p2Before = st.zones.hand(2).size();

    e.step(); // Draw 阶段触发一次加班，跳过摸牌直接进入 Play
    PIG_CHECK(st.phase == TurnPhase::Play, "Dagong Jiaban skips draw and moves to Play (B-05)");
    PIG_CHECK(st.zones.hand(1).size() == handBefore + 9, "Dagong steals exactly 1 from each of 9 higher-HP players (B-05)");
    PIG_CHECK(st.zones.hand(2).size() == p2Before - 1, "each target loses exactly 1 card (not 3x) (B-05)");

    // 测试「猝死」：手牌 > maxHp(4)，当前 hp=1，清空手牌里全部桃保证触发濒死测试扣血量
    clearHandToDiscard(st, 1);
    for (int k = 0; k < 5; ++k) {
        const CardId kCard = findCard('K', k);
        moveToHand(st, kCard, 1);
    }
    // 放 1 张桃在手牌中以便验证仅需 1 颗桃即可救回至 1 血（若双重扣血变成 -1 血则会死亡！）
    const CardId onePeach = findCard('P', 0);
    moveToHand(st, onePeach, 1);
    st.player(1).hp = 1;
    st.phase = TurnPhase::End;
    e.step();
    PIG_CHECK(st.player(1).alive && st.player(1).hp == 1,
              "Dagong Cusi loses exactly 1 HP so 1 peach saves back to 1 HP (B-08)");
}

void testJiahaoEmptyPileNoDuplicateCards() {
    // 验证 B-02 修复：嘉豪猪触发「是嘉豪」且抽牌堆为空时走弃牌堆洗牌，绝不调用 buildDeck() 复制牌
    GameEngine e;
    MatchConfig cfg{};
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 33;
    cfg.useFixedCharacters = true;
    cfg.useFixedTeamOrder = true;
    cfg.fixedCharacters.fill(CHAR_NONE);
    cfg.fixedCharacters[5] = CHAR_JIAHAO; // 蓝1
    e.initMatch(cfg);

    auto& st = e.mutableStateForTest();
    st.currentPlayer = 1;
    st.phase = TurnPhase::Play;
    const CardId killCard = findCard('K', 0, SUIT_CLUB);
    moveToHand(st, killCard, 1);

    // 清空抽牌堆至弃牌堆
    while (!st.zones.drawPile().empty()) {
        const CardId top = st.zones.drawPile().front();
        (void)st.zones.moveCard(top, CardLocation::drawPile(), CardLocation::discardPile());
    }
    PIG_CHECK(st.zones.drawPile().empty(), "draw pile emptied before Jiahao judge");

    e.applyCommand({ CommandType::PlayCard, 1, killCard, PlayerId{6}, std::nullopt, 0, SkillChoice::None });
    std::string err;
    PIG_CHECK(GameEngine::validateCardIntegrity(st, &err),
              "Jiahao with empty drawPile preserves 162 unique cards (B-02): " + err);
}

void testConversionsAndActiveSkills() {
    // 测试舔芋(♠奇数→桃+摸1+真香+1)、羽球(♦→不可闪杀+下网)、饿饿(桃→杀命中回1)、导员请假条、嘉欣叫错了、早八闹钟、困困惊醒、仁王盾黑桃杀
    GameEngine e;
    MatchConfig cfg{};
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 44;
    cfg.useFixedCharacters = true;
    cfg.useFixedTeamOrder = true;
    cfg.fixedCharacters = {
        CHAR_TIANYU, CHAR_YUQIU, CHAR_EE, CHAR_DAOYUAN, CHAR_JIAXIN,
        CHAR_CUIPI, CHAR_KUNKUN, CHAR_JIAHAO, CHAR_ZAOBA, CHAR_QINGZHONG
    };
    e.initMatch(cfg);
    auto& st = e.mutableStateForTest();

    // 1. 舔芋猪(1号)：用奇数点♠牌当桃，触发真香(+2血) + 奇数摸1
    st.currentPlayer = 1;
    st.phase = TurnPhase::Play;
    st.player(1).hp = 1;
    st.player(1).firstPeach = true;
    const CardId oddSpade = findCard(0, 0, SUIT_SPADE, 7); // ♠7
    moveToHand(st, oddSpade, 1);
    const size_t tianyuHandBefore = st.zones.hand(1).size();
    const auto r1 = e.applyCommand({ CommandType::PlayCard, 1, oddSpade, PlayerId{1}, std::nullopt, 'P', SkillChoice::None });
    PIG_CHECK(r1.outcome == ActionOutcome::Applied, "Tianyu spade-as-peach applied (B-07)");
    PIG_CHECK(st.player(1).hp == 3, "Tianyu Zhenxiang heals +2 on first peach (B-07)");
    PIG_CHECK(st.zones.hand(1).size() == tianyuHandBefore, "Tianyu odd spade draws 1 after spending 1");

    // 2. 羽球猪(2号) vs 脆皮猪(6号，给脆皮满手【闪】)：♦牌当不可闪杀命中 + 脆皮受伤+1 => 扣2血
    st.currentPlayer = 2;
    st.phase = TurnPhase::Play;
    st.player(2).killUsed = 0;
    st.player(2).damageDealt = 0;
    st.player(6).hp = 4;
    clearHandToDiscard(st, 6);
    moveToHand(st, findCard('D', 0), 6);
    moveToHand(st, findCard('D', 1), 6);
    // 2号与6号距离为2，给2号一把射程2武器
    const CardId qinggang = findCard('E', 0, std::nullopt, std::nullopt, "青釭剑");
    PIG_CHECK(st.zones.replaceSingleSlotCard(qinggang, st.zones.locationOf(qinggang), CardLocation::equip(2, kEquipSlotWeapon)),
              "equip weapon on Yuqiu");
    const CardId diamondCard = findCard('D', 0, SUIT_DIAMOND);
    moveToHand(st, diamondCard, 2);
    const auto r2 = e.applyCommand({ CommandType::PlayCard, 2, diamondCard, PlayerId{6}, std::nullopt, 'K', SkillChoice::None });
    PIG_CHECK(r2.outcome == ActionOutcome::Applied, "Yuqiu diamond-as-undodgeable-kill applied (B-07)");
    PIG_CHECK(st.player(6).hp == 2, "Yuqiu undodgeable kill bypasses Dodge + Cuipi +1 dmg => 4->2 (B-07)");

    // 3. 饿饿猪(3号)：桃当杀命中无闪目标(8号嘉豪先置 shijiahaoUsed=true)，自身回 1 血
    st.currentPlayer = 3;
    st.phase = TurnPhase::Play;
    st.player(3).hp = 3;
    st.player(3).killUsed = 0;
    st.player(8).hp = 4;
    st.player(8).shijiahaoUsed = true;
    clearHandToDiscard(st, 8);
    const CardId peachAsKill = findCard('P', 0);
    moveToHand(st, peachAsKill, 3);
    const auto r3 = e.applyCommand({ CommandType::PlayCard, 3, peachAsKill, PlayerId{8}, std::nullopt, 'K', SkillChoice::None });
    PIG_CHECK(r3.outcome == ActionOutcome::Applied, "Ee peach-as-kill applied (B-07)");
    PIG_CHECK(st.player(8).hp == 3, "Ee kill deals 1 dmg");
    PIG_CHECK(st.player(3).hp == 4, "Ee Ganfan heals +1 on hit");

    // 4. 导员猪(4号)请假条：弃♣奶1号并给1号挂 cannotKill
    st.currentPlayer = 4;
    st.phase = TurnPhase::Play;
    st.player(4).qingjiaUsed = false;
    st.player(1).hp = 2;
    const CardId clubCard = findCard(0, 0, SUIT_CLUB);
    moveToHand(st, clubCard, 4);
    const auto r4 = e.applyCommand({ CommandType::UseSkill, 4, clubCard, PlayerId{1}, std::nullopt, 0, SkillChoice::DaoyuanLeave });
    PIG_CHECK(r4.outcome == ActionOutcome::Applied, "Daoyuan Leave skill applied");
    PIG_CHECK(st.player(1).hp == 3 && st.player(1).cannotKill, "Daoyuan heals target and sets cannotKill");

    // 5. 嘉欣猪(5号)叫错了：指定8号嘉豪猪触发双效（摸1+弃1）
    st.currentPlayer = 5;
    st.phase = TurnPhase::Play;
    st.player(5).jiaxinUsed = false;
    clearHandToDiscard(st, 8);
    moveToHand(st, findCard('K', 3), 8);
    const auto r5 = e.applyCommand({ CommandType::UseSkill, 5, kNoCard, PlayerId{8}, std::nullopt, 0, SkillChoice::JiaxinDiscard });
    PIG_CHECK(r5.outcome == ActionOutcome::Applied, "Jiaxin skill on Jiahao applied");
    PIG_CHECK(st.zones.hand(8).size() == 1, "Jiahao drew 1 and discarded 1 => size stays 1");

    // 6. 早八猪(9号)闹钟：损2血重铸2张牌
    st.currentPlayer = 9;
    st.phase = TurnPhase::Play;
    st.player(9).hp = 2;
    st.player(9).alarmUsed = false;
    const size_t zaobaHand = st.zones.hand(9).size();
    const auto r6 = e.applyCommand({ CommandType::UseSkill, 9, kNoCard, std::nullopt, std::nullopt, 0, SkillChoice::ZaobaAlarm });
    PIG_CHECK(r6.outcome == ActionOutcome::Applied && st.zones.hand(9).size() == zaobaHand, "Zaoba Alarm recasts lost-HP cards");

    // 7. 轻重猪(10号)：自然牌组中红♠/黑♥不存在，调用被拒绝且状态哈希不变
    st.currentPlayer = 10;
    st.phase = TurnPhase::Play;
    const uint64_t qzBefore = computeLogicalStateHash(st);
    const auto r7 = e.applyCommand({ CommandType::UseSkill, 10, st.zones.hand(10).front(), PlayerId{6}, std::nullopt, 0, SkillChoice::QingzhongDraw });
    PIG_CHECK(r7.outcome == ActionOutcome::Rejected && computeLogicalStateHash(st) == qzBefore,
              "Qingzhong impossible red-spade rejected with zero mutation");

    // 8. 仁王盾对黑桃杀同样生效（修复 cards.h 黑桃杀 isBlack=false 问题）
    const CardId renwang = findCard('E', 0, std::nullopt, std::nullopt, "仁王盾");
    const CardId spadeKill = findCard('K', 0, SUIT_SPADE);
    PIG_CHECK(cardIsBlack(spadeKill), "spade Kill is black");
    st.currentPlayer = 1;
    st.phase = TurnPhase::Play;
    st.player(1).cannotKill = false;
    st.player(1).killUsed = 0;
    st.player(6).hp = 4;
    PIG_CHECK(st.zones.replaceSingleSlotCard(renwang, st.zones.locationOf(renwang), CardLocation::equip(6, kEquipSlotArmor)),
              "equip Renwang shield");
    moveToHand(st, spadeKill, 1);
    const auto r8 = e.applyCommand({ CommandType::PlayCard, 1, spadeKill, PlayerId{6}, std::nullopt, 0, SkillChoice::None });
    PIG_CHECK(r8.outcome == ActionOutcome::Applied && st.player(6).hp == 4, "Renwang shield blocks spade Kill");

    // 9. 困困猪(7号)翻面被过河拆桥指定时发动「惊醒」弃基本牌免疫并翻回正面
    st.currentPlayer = 1;
    st.phase = TurnPhase::Play;
    st.player(7).flipped = true;
    clearHandToDiscard(st, 7);
    const CardId basicInKunkun = findCard('D', 2);
    moveToHand(st, basicInKunkun, 7);
    const CardId dismantleCard = findCard('G', 0);
    moveToHand(st, dismantleCard, 1);
    const auto r9 = e.applyCommand({ CommandType::PlayCard, 1, dismantleCard, PlayerId{7}, std::nullopt, 0, SkillChoice::None });
    PIG_CHECK(r9.outcome == ActionOutcome::Negated && !st.player(7).flipped,
              "Kunkun Wake discards basic card, negates trick, and flips face-up");

    // 10. 团战击杀蓝队不发放经典模式「杀反猪摸3牌」奖励（验证 B-10 修复）
    st.currentPlayer = 1;
    st.phase = TurnPhase::Play;
    st.player(1).killUsed = 0;
    // 卸载蓝1仁王盾，置其 1 血且无手牌
    (void)st.zones.moveCard(renwang, CardLocation::equip(6, kEquipSlotArmor), CardLocation::discardPile());
    clearHandToDiscard(st, 6);
    st.player(6).hp = 1;
    const CardId clubKill = findCard('K', 2, SUIT_CLUB);
    moveToHand(st, clubKill, 1);
    const size_t killerHandBefore = st.zones.hand(1).size();
    e.applyCommand({ CommandType::PlayCard, 1, clubKill, PlayerId{6}, std::nullopt, 0, SkillChoice::None });
    PIG_CHECK(!st.player(6).alive, "Blue 1 died");
    // 注意脆皮猪爆金币可能触发弃手牌或翻面，但绝不应出现 +3 赏金摸牌
    PIG_CHECK(st.zones.hand(1).size() <= killerHandBefore, "TeamBattle kill does NOT trigger classic +3 rebel bounty (B-10)");

    std::string err;
    PIG_CHECK(GameEngine::validateCardIntegrity(st, &err), "full skill suite card integrity: " + err);
    PIG_CHECK(GameEngine::validateTeamSlots(st, &err), "full skill suite team slots: " + err);
}

} // namespace

void runSkillTests() {
    testCharDefsAlignment();
    testBingliangSkipsDrawNotPlay();
    testDagongJiabanOnceAndCusiSingleLoseHp();
    testJiahaoEmptyPileNoDuplicateCards();
    testConversionsAndActiveSkills();
}
