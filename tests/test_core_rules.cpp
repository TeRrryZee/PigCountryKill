#include "tests/test_harness.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "core/card_zones.h"
#include "core/cards.h"
#include "core/characters.h"
#include "core/game_engine.h"
#include "core/logger.h"
#include "core/replay.h"
#include "core/rng.h"
#include "core/state_hash.h"
#include "core/versions.h"

using namespace pig;

void runSkillTests();

namespace {

// 仅用于测试 RNG 隔离的虚拟策略：消耗大量 aiRng 但始终返回第一个非 EndPlayPhase 命令（或 EndPlayPhase）
class NoisyFirstMovePolicy final : public IAIPolicy {
public:
    explicit NoisyFirstMovePolicy(int extraDraws) : extraDraws_(extraDraws) {}
    PolicyMetadata metadata() const override {
        PolicyMetadata m{};
        m.name = "NoisyTest";
        m.version = 1;
        return m;
    }
    PolicyDecision decidePlay(const PlayerObservation& /*obs*/,
                              const std::vector<GameCommand>& legalCmds,
                              std::mt19937_64& aiRng) override {
        for (int i = 0; i < extraDraws_; ++i) (void)aiRng();
        PolicyDecision d{};
        d.command = legalCmds.front();
        return d;
    }
    PolicyDecision decideResponse(const PlayerObservation& /*obs*/,
                                  const ResponseContext& ctx,
                                  const std::vector<GameCommand>& legalResponses,
                                  std::mt19937_64& aiRng) override {
        for (int i = 0; i < extraDraws_; ++i) (void)aiRng();
        PolicyDecision d{};
        d.command = (ctx.kind == ResponseKind::Wuxie) ? legalResponses.back() : legalResponses.front();
        return d;
    }
private:
    int extraDraws_ = 0;
};

CardId findCardBy(char type, int nth = 0, std::optional<Suit> suit = std::nullopt,
                  std::optional<int> rank = std::nullopt, const char* exactName = nullptr) {
    int seen = 0;
    for (int i = 0; i < DECK_SIZE; ++i) {
        const CardId id = static_cast<CardId>(i);
        if (type != 0 && cardType(id) != type) continue;
        if (suit.has_value() && cardSuit(id) != *suit) continue;
        if (rank.has_value() && cardRank(id) != *rank) continue;
        if (exactName != nullptr && std::string(cardName(id)) != exactName) continue;
        if (seen == nth) return id;
        seen++;
    }
    return kNoCard;
}

void testRngIsolationAndDeterminism() {
    RngSuite s1(99887766ULL);
    RngSuite s2(99887766ULL);

    // 消耗 Player 1 的 aiRng 和 Gambler 0 的 gamblerRng 和 commentaryRng 1000 次
    for (int i = 0; i < 1000; ++i) {
        (void)s1.aiPlayerRng[1]();
        (void)s1.gamblerRng[0]();
        (void)s1.commentaryRng();
    }

    // 验证其他玩家 aiRng、其他赌徒 gamblerRng、gameRng 与 bettingSetupRng 零受影响
    PIG_CHECK(s1.gameRng() == s2.gameRng(), "gameRng isolated from ai/gambler/commentary RNG");
    PIG_CHECK(s1.bettingSetupRng() == s2.bettingSetupRng(), "bettingSetupRng isolated");
    for (size_t pid = 2; pid <= kMaxPlayers; ++pid) {
        PIG_CHECK(s1.aiPlayerRng[pid]() == s2.aiPlayerRng[pid](),
                  "aiPlayerRng[" + std::to_string(pid) + "] isolated from player 1");
    }
    for (size_t g = 1; g < kMaxGamblers; ++g) {
        PIG_CHECK(s1.gamblerRng[g]() == s2.gamblerRng[g](),
                  "gamblerRng[" + std::to_string(g) + "] isolated from gambler 0");
    }

    // 更换 AI 随机消耗量（同决策）不影响游戏随机流与结果；预消耗 commentaryRng 不影响比赛结果
    MatchConfig cfg{};
    cfg.matchId = 101;
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 123456789ULL;
    cfg.silentLog = true;
    cfg.recordReplay = true;

    GameEngine eA, eB;
    eA.setDefaultPolicy(std::make_unique<NoisyFirstMovePolicy>(0));
    eB.setDefaultPolicy(std::make_unique<NoisyFirstMovePolicy>(50));
    eA.initMatch(cfg);
    eB.initMatch(cfg);
    // 预消耗 eB 的 commentaryRng 1000 次
    for (int i = 0; i < 1000; ++i) (void)eB.rngSuiteForTest().commentaryRng();

    while (!eA.isGameOver()) eA.step();
    while (!eB.isGameOver()) eB.step();

    PIG_CHECK(eA.result().termination != MatchTermination::AbortedByStepCap, "match A finishes normally");
    PIG_CHECK(eA.result().finalStateHash == eB.result().finalStateHash,
              "noisy aiRng & commentaryRng consumption preserves identical finalStateHash");
    PIG_CHECK(eA.result().winnerTeam == eB.result().winnerTeam &&
              eA.result().isDraw == eB.result().isDraw &&
              eA.result().totalSteps == eB.result().totalSteps,
              "deterministic replay produces identical MatchResult");
}

void testCardLocationAtomicTransferAndIntegrity() {
    CardZoneRegistry reg;
    std::mt19937_64 rng(42);
    reg.initFullDeck(5);
    std::string err;
    PIG_CHECK(reg.validateIntegrity(&err), "fresh deck integrity: " + err);

    const CardId c0 = 0;
    const CardId c1 = 1;
    // 1. 来源错误必须拒绝且零修改
    PIG_CHECK(!reg.moveCard(c0, CardLocation::hand(1), CardLocation::discardPile(), &err),
              "moveCard rejects wrong expectedFrom");
    PIG_CHECK(reg.locationOf(c0) == CardLocation::drawPile(), "failed move leaves location untouched");

    // 2. 正常移至手牌与装备槽位（含具体 slotIndex）
    PIG_CHECK(reg.moveCard(c0, CardLocation::drawPile(), CardLocation::hand(1), &err), "draw -> hand(1)");
    PIG_CHECK(reg.moveCard(c1, CardLocation::drawPile(), CardLocation::hand(1), &err), "draw -> hand(1) c1");
    PIG_CHECK(reg.moveCard(c0, CardLocation::hand(1), CardLocation::equip(1, kEquipSlotWeapon), &err),
              "hand(1) -> equip(1, Weapon)");
    // 目标槽位已占用，普通 moveCard 必须拒绝
    PIG_CHECK(!reg.moveCard(c1, CardLocation::hand(1), CardLocation::equip(1, kEquipSlotWeapon), &err),
              "moveCard rejects occupied single-card equip slot");
    PIG_CHECK(reg.locationOf(c1) == CardLocation::hand(1), "c1 still in hand(1)");

    // replaceSingleSlotCard 原子替换并把旧牌移入弃牌堆
    CardId displaced = kNoCard;
    PIG_CHECK(reg.replaceSingleSlotCard(c1, CardLocation::hand(1), CardLocation::equip(1, kEquipSlotWeapon),
                                        &displaced, &err), "replaceSingleSlotCard succeeds");
    PIG_CHECK(displaced == c0, "displaced card is c0");
    PIG_CHECK(reg.locationOf(c0) == CardLocation::discardPile(), "c0 moved to discardPile");
    PIG_CHECK(reg.locationOf(c1) == CardLocation::equip(1, kEquipSlotWeapon), "c1 in equip Weapon slot");
    PIG_CHECK(reg.validateIntegrity(&err), "integrity after slot replace: " + err);

    // 3. 抽牌堆与弃牌堆同空时绝不凭空造牌（验证 B-01 修复）
    // 把弃牌堆的 c0 也摸到玩家手牌
    PIG_CHECK(reg.moveCard(c0, CardLocation::discardPile(), CardLocation::hand(2), &err), "c0 -> hand(2)");
    while (!reg.drawPile().empty()) {
        auto drawn = reg.drawTopTo(CardLocation::hand(3), rng);
        PIG_CHECK(drawn.has_value(), "draw succeeds while pile non-empty");
    }
    PIG_CHECK(reg.drawPile().empty() && reg.discardPile().empty(), "both draw & discard empty");
    auto emptyDraw = reg.drawTopTo(CardLocation::hand(4), rng);
    PIG_CHECK(!emptyDraw.has_value(), "drawTopTo returns nullopt when both piles empty (B-01)");
    PIG_CHECK(reg.validateIntegrity(&err), "162 cards strictly unique when piles empty: " + err);
}

void testRejectedInvarianceAndNegatedContinuation() {
    GameEngine engine;
    MatchConfig cfg{};
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 777;
    cfg.useFixedCharacters = true;
    cfg.useFixedTeamOrder = true;
    cfg.fixedCharacters = {
        CHAR_NONE, CHAR_NONE, CHAR_NONE, CHAR_NONE, CHAR_NONE,
        CHAR_JIAHAO, CHAR_KUNKUN, CHAR_NONE, CHAR_NONE, CHAR_NONE
    };
    engine.initMatch(cfg);

    auto& st = engine.mutableStateForTest();
    st.currentPlayer = 1;
    st.phase = TurnPhase::Play;
    st.player(1).killUsed = 0;
    st.player(1).hp = st.player(1).maxHp;

    // 确保 1 号手牌里有一张普通杀和一张桃，并把嘉豪(6号)和队友(2号)与远距蓝3(8号)准备好
    const CardId killCard = findCardBy('K', 0, SUIT_CLUB);
    const CardId killCard2 = findCardBy('K', 1, SUIT_CLUB);
    const CardId peachCard = findCardBy('P', 0);
    PIG_CHECK(killCard != kNoCard && killCard2 != kNoCard && peachCard != kNoCard, "found test cards");

    // 把这三张牌移入 1 号手牌
    for (CardId cid : { killCard, killCard2, peachCard }) {
        const CardLocation loc = st.zones.locationOf(cid);
        if (loc != CardLocation::hand(1)) {
            PIG_CHECK(st.zones.moveCard(cid, loc, CardLocation::hand(1)), "stage card to hand(1)");
        }
    }

    auto assertRejectedUnchanged = [&](const GameCommand& badCmd, RejectReason expectedReason, const std::string& label) {
        const uint64_t hashBefore = computeLogicalStateHash(st);
        const uint64_t seqBefore = st.nextEventSeq;
        const auto rngBefore = serializeRngState(st.gameRng);
        const auto handBefore = st.zones.hand(1);
        const CommandResult r = engine.applyCommand(badCmd);
        PIG_CHECK(r.outcome == ActionOutcome::Rejected, label + " must be Rejected");
        PIG_CHECK(r.rejectReason == expectedReason, label + " exact RejectReason");
        PIG_CHECK(r.events.empty(), label + " emits zero events");
        PIG_CHECK(computeLogicalStateHash(st) == hashBefore, label + " preserves logical state hash");
        PIG_CHECK(st.nextEventSeq == seqBefore, label + " preserves nextEventSeq");
        PIG_CHECK(serializeRngState(st.gameRng) == rngBefore, label + " preserves gameRng");
        PIG_CHECK(st.zones.hand(1) == handBefore, label + " preserves hand");
    };

    // 1. 团战对队友(2号)出杀 -> FriendlyFireForbidden
    assertRejectedUnchanged({ CommandType::PlayCard, 1, killCard, PlayerId{2}, std::nullopt, 0, SkillChoice::None },
                            RejectReason::FriendlyFireForbidden, "friendly-fire Kill");
    // 2. 超出攻击距离（红1 vs 蓝3 距离=3 > 射程1）-> OutOfRange
    assertRejectedUnchanged({ CommandType::PlayCard, 1, killCard, PlayerId{8}, std::nullopt, 0, SkillChoice::None },
                            RejectReason::OutOfRange, "out-of-range Kill");
    // 3. 满血吃桃 -> FullHpNoHeal
    assertRejectedUnchanged({ CommandType::PlayCard, 1, peachCard, PlayerId{1}, std::nullopt, 0, SkillChoice::None },
                            RejectReason::FullHpNoHeal, "full-hp Peach");
    // 4. 翻面困困猪(7号, 先给1号配距离2武器使其在射程内) -> TargetImmuneFlipped
    st.player(7).flipped = true;
    const CardId sword2 = findCardBy('E', 0, std::nullopt, std::nullopt, "青釭剑");
    PIG_CHECK(st.zones.replaceSingleSlotCard(sword2, st.zones.locationOf(sword2), CardLocation::equip(1, kEquipSlotWeapon)),
              "equip range-2 weapon");
    assertRejectedUnchanged({ CommandType::PlayCard, 1, killCard, PlayerId{7}, std::nullopt, 0, SkillChoice::None },
                            RejectReason::TargetImmuneFlipped, "flipped Kunkun target");

    // 5. 合法出杀被嘉豪猪(6号)展示♥抵消 -> 返回 Negated，牌入弃牌堆，且不出牌阶段终止（验证 B-03 & B-04 修复）
    const CardId heartTop = findCardBy('P', 1, SUIT_HEART);
    PIG_CHECK(heartTop != kNoCard, "found heart card for Jiahao");
    // 把 heartTop 放到抽牌堆顶：通过先把所有 drawPile 中除 heartTop 移走再放回太繁琐，直接确保 drawPile 顶是 heartTop
    {
        std::vector<CardId> deck(DECK_SIZE);
        for (int i = 0; i < DECK_SIZE; ++i) deck[i] = static_cast<CardId>(i);
        // 用简单方式：先把 heartTop 移到 discard 再清空 draw？不如直接放一张已知红桃在 drawPile front
        // 先检查 drawPile front 是否为红桃，如果不是则用测试牌堆重排
        const CardLocation hloc = st.zones.locationOf(heartTop);
        if (hloc != CardLocation::drawPile()) {
            (void)st.zones.moveCard(heartTop, hloc, CardLocation::drawPile());
        }
        // 把 drawPile 顶的非红桃移到弃牌堆直到顶牌是红桃（合法物理转移，保持162张守恒）
        while (!st.zones.drawPile().empty() && cardSuit(st.zones.drawPile().front()) != SUIT_HEART) {
            const CardId top = st.zones.drawPile().front();
            (void)st.zones.moveCard(top, CardLocation::drawPile(), CardLocation::discardPile());
        }
    }
    PIG_CHECK(!st.zones.drawPile().empty() && cardSuit(st.zones.drawPile().front()) == SUIT_HEART,
              "top of draw pile is heart");
    st.player(6).shijiahaoUsed = false;
    const CommandResult negRes = engine.applyCommand({ CommandType::PlayCard, 1, killCard, PlayerId{6}, std::nullopt, 0, SkillChoice::None });
    PIG_CHECK(negRes.outcome == ActionOutcome::Negated, "Jiahao heart negation returns ActionOutcome::Negated (B-04)");
    PIG_CHECK(st.zones.locationOf(killCard) == CardLocation::discardPile(), "negated killCard moved to discardPile (B-03)");
    PIG_CHECK(st.phase == TurnPhase::Play, "Negated action does NOT prematurely end Play phase (B-04)");
    std::string err;
    PIG_CHECK(GameEngine::validateCardIntegrity(st, &err), "card integrity after Negated: " + err);
}

void testTeamDistanceWithMounts() {
    GameEngine engine;
    MatchConfig cfg{};
    cfg.mode = MatchMode::TeamBattle;
    cfg.masterSeed = 888;
    cfg.useFixedCharacters = true;
    cfg.useFixedTeamOrder = true;
    cfg.fixedCharacters = {
        CHAR_NONE, CHAR_DAOYUAN, CHAR_NONE, CHAR_NONE, CHAR_NONE,
        CHAR_NONE, CHAR_NONE, CHAR_NONE, CHAR_NONE, CHAR_NONE
    };
    engine.initMatch(cfg);
    auto& st = engine.mutableStateForTest();

    // 初始对位：红1(pid=1,slot=1) vs 蓝1(pid=6,slot=1)=1，vs 蓝2(pid=7,slot=2)=2，vs 蓝3(pid=8,slot=3)=3
    PIG_CHECK(GameEngine::computeDistance(st, 1, 6) == 1, "Team opposing slot 1-1 dist=1");
    PIG_CHECK(GameEngine::computeDistance(st, 1, 7) == 2, "Team slot 1-2 dist=2");
    PIG_CHECK(GameEngine::computeDistance(st, 1, 8) == 3, "Team slot 1-3 dist=3");

    // 蓝1 装 +1 马 -> 红1 打 蓝1 距离应变为 2（验证 B-09 修复）
    const CardId p1Horse = findCardBy('E', 0, std::nullopt, std::nullopt, "绝影");
    const CardId m1Horse = findCardBy('E', 0, std::nullopt, std::nullopt, "赤兔");
    PIG_CHECK(st.zones.replaceSingleSlotCard(p1Horse, st.zones.locationOf(p1Horse), CardLocation::equip(6, kEquipSlotMountP1)),
              "equip +1 mount on Blue 1");
    PIG_CHECK(GameEngine::computeDistance(st, 1, 6) == 2, "Team +1 mount increases distance to 2 (B-09)");

    // 红1 再装 -1 马 -> 距离回到 1
    PIG_CHECK(st.zones.replaceSingleSlotCard(m1Horse, st.zones.locationOf(m1Horse), CardLocation::equip(1, kEquipSlotMountM1)),
              "equip -1 mount on Red 1");
    PIG_CHECK(GameEngine::computeDistance(st, 1, 6) == 1, "Team -1 mount reduces distance back to 1 (B-09)");

    // 导员猪(pid=2) 无视距离，对蓝3(pid=8) +1马依然为 1
    PIG_CHECK(GameEngine::computeDistance(st, 2, 8) == 1, "Daoyuan ignores distance in TeamBattle");
}

void testTerminalPrecedenceAndStepCap() {
    // 1. 5v5 团战全分支终局判定
    {
        GameEngine e;
        MatchConfig cfg{};
        cfg.mode = MatchMode::TeamBattle;
        cfg.maxRounds = 20;
        e.initMatch(cfg);
        auto& st = e.mutableStateForTest();

        // 双方同时全灭 -> 平局
        for (auto& p : st.players) { p.alive = false; p.hp = 0; }
        auto v = GameEngine::checkTerminal(st);
        PIG_CHECK(v.termination == MatchTermination::Normal && v.isDraw && v.winnerTeam == TeamId::None,
                  "TeamBattle simultaneous wipeout -> draw");

        // 20 轮上限：红2活(共2血) vs 蓝1活(共5血) -> 存活人数优先，红胜
        st.players[0].alive = true; st.players[0].hp = 1;
        st.players[1].alive = true; st.players[1].hp = 1;
        st.players[5].alive = true; st.players[5].hp = 5;
        st.round = 21;
        v = GameEngine::checkTerminal(st);
        PIG_CHECK(v.termination == MatchTermination::RoundLimit && !v.isDraw && v.winnerTeam == TeamId::Red,
                  "TeamBattle round limit: alive count beats total HP");

        // 20 轮上限：存活同为 2，比较总血量（蓝胜）
        st.players[6].alive = true; st.players[6].hp = 1;
        v = GameEngine::checkTerminal(st);
        PIG_CHECK(v.termination == MatchTermination::RoundLimit && !v.isDraw && v.winnerTeam == TeamId::Blue,
                  "TeamBattle round limit: tie alive count resolved by total HP");

        // 20 轮上限：存活与总血量均相等 -> 真平局
        st.players[0].hp = 3; st.players[1].hp = 3; // 红总6血 vs 蓝总6血
        v = GameEngine::checkTerminal(st);
        PIG_CHECK(v.termination == MatchTermination::RoundLimit && v.isDraw && v.winnerTeam == TeamId::None,
                  "TeamBattle round limit: equal alive & HP -> true draw");
    }

    // 2. 经典模式 60 轮严格字典序 (aliveCount, totalAliveHp)（第三轮 P0-5）
    {
        GameEngine e;
        MatchConfig cfg{};
        cfg.mode = MatchMode::Classic;
        cfg.playerCount = 5;
        cfg.maxRounds = 60;
        cfg.useFixedIdentities = true;
        cfg.fixedIdentities = { ID_MP, ID_ZP, ID_FP, ID_FP, ID_NJ };
        e.initMatch(cfg);
        auto& st = e.mutableStateForTest();

        // 60 轮：主+忠 2人共2血 vs 反贼 1人5血 vs 内奸 1人5血 -> 字典序存活人数优先，主猪阵营胜
        for (auto& p : st.players) { p.alive = false; p.hp = 0; }
        st.players[0].alive = true; st.players[0].hp = 1; // MP
        st.players[1].alive = true; st.players[1].hp = 1; // ZP
        st.players[2].alive = true; st.players[2].hp = 5; // FP
        st.players[4].alive = true; st.players[4].hp = 5; // NJ
        st.round = 61;
        auto v = GameEngine::checkTerminal(st);
        PIG_CHECK(v.termination == MatchTermination::RoundLimit && !v.isDraw && v.winnerLabel == "主猪",
                  "Classic 60-round lexicographic: (2,2) beats (1,5)");

        // 若主忠(1人,3血) 与 反贼(1人,3血) 并列第一 -> 平局
        st.players[1].alive = false; st.players[1].hp = 0;
        st.players[0].hp = 3;
        st.players[2].hp = 3;
        st.players[4].hp = 2;
        v = GameEngine::checkTerminal(st);
        PIG_CHECK(v.termination == MatchTermination::RoundLimit && v.isDraw && v.winnerLabel == "平局",
                  "Classic 60-round lexicographic tie -> draw");
    }

    // 3. Step Cap 步数熔断 -> AbortedByStepCap（绝不判真平局）
    {
        GameEngine e;
        MatchConfig cfg{};
        cfg.mode = MatchMode::TeamBattle;
        cfg.masterSeed = 555;
        cfg.maxSteps = 4;
        e.initMatch(cfg);
        while (!e.isGameOver()) e.step();
        PIG_CHECK(e.result().termination == MatchTermination::AbortedByStepCap, "step cap triggers AbortedByStepCap");
        PIG_CHECK(!e.result().isDraw && e.result().winnerTeam == TeamId::None,
                  "AbortedByStepCap is neither win nor draw");
    }
}

void testReplayRoundTripAndVersionReject() {
    MatchConfig cfg{};
    cfg.matchId = 2026;
    cfg.mode = MatchMode::Classic;
    cfg.playerCount = 6;
    cfg.masterSeed = 31415926ULL;
    cfg.silentLog = true;
    cfg.recordReplay = true;

    GameEngine e;
    e.initMatch(cfg);
    while (!e.isGameOver()) e.step();
    PIG_CHECK(e.result().termination != MatchTermination::AbortedByStepCap, "replay match completed");

    const std::string path = (std::filesystem::temp_directory_path() / "pig_test_replay.jsonl").string();
    std::string err;
    PIG_CHECK(e.replayLog().saveToFile(path, &err), "save replay: " + err);

    ReplayLog loaded;
    PIG_CHECK(ReplayLog::loadFromFile(path, loaded, &err), "load replay: " + err);
    PIG_CHECK(loaded.header.rulesetVersion == RULESET_VERSION, "replay rulesetVersion preserved");
    PIG_CHECK(loaded.header.replaySchemaVersion == REPLAY_SCHEMA_VERSION, "replay schemaVersion preserved");
    PIG_CHECK(loaded.header.rngAlgoVersion == RNG_ALGO_VERSION, "replay rngAlgoVersion preserved");
    PIG_CHECK(loaded.footer.finalStateHash == e.result().finalStateHash, "replay finalStateHash matches");

    // 篡改 rulesetVersion 必须被拒绝
    std::ifstream in(path);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    const std::string badNeedle = "\"rulesetVersion\":" + std::to_string(RULESET_VERSION);
    const size_t pos = content.find(badNeedle);
    PIG_CHECK(pos != std::string::npos, "found rulesetVersion in replay file");
    if (pos != std::string::npos) {
        content.replace(pos, badNeedle.size(), "\"rulesetVersion\":999");
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << content;
        out.close();
        ReplayLog badLog;
        PIG_CHECK(!ReplayLog::loadFromFile(path, badLog, &err), "incompatible rulesetVersion rejected");
    }
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

void testLoggerBoundedRotation() {
    const std::string logPath = (std::filesystem::temp_directory_path() / "pig_test_bounded.log").string();
    const std::string bakPath = logPath + ".1";
    std::error_code ec;
    std::filesystem::remove(logPath, ec);
    std::filesystem::remove(bakPath, ec);

    Logger::instance().configureFile(logPath, 4096);
    Logger::instance().setLevel(LogLevel::Warn);
    for (int i = 0; i < 600; ++i) {
        PIG_LOG_WARN("test", "bounded log test payload entry #" + std::to_string(i));
    }
    Logger::instance().configureFile(""); // 关闭文件写入

    uintmax_t totalBytes = 0;
    if (std::filesystem::exists(logPath, ec)) totalBytes += std::filesystem::file_size(logPath, ec);
    if (std::filesystem::exists(bakPath, ec)) totalBytes += std::filesystem::file_size(bakPath, ec);
    PIG_CHECK(totalBytes > 0 && totalBytes <= 10240,
              "logger disk footprint bounded by rotation, actual=" + std::to_string(totalBytes));
    PIG_CHECK(Logger::instance().recentEntries().size() <= Logger::kMaxRingEntries,
              "logger memory ring buffer bounded");

    std::filesystem::remove(logPath, ec);
    std::filesystem::remove(bakPath, ec);
}

} // namespace

int main() {
    Logger::instance().configureFile("");
    Logger::instance().setLevel(LogLevel::Error);

    pig_test::LeakGuard leakGuard;
    {
        testRngIsolationAndDeterminism();
        testCardLocationAtomicTransferAndIntegrity();
        testRejectedInvarianceAndNegatedContinuation();
        testTeamDistanceWithMounts();
        testTerminalPrecedenceAndStepCap();
        testReplayRoundTripAndVersionReject();
        testLoggerBoundedRotation();
        runSkillTests();
    }

    // 清理日志环形缓冲再核查泄漏
    Logger::instance().clearRing();
    if (!leakGuard.verifyZeroLeaks()) {
        pig_test::failureCount()++;
    }

    if (pig_test::failureCount() != 0) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " / " << pig_test::checkCount() << " checks failed\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount() << " core & skill checks passed (0 leaks)\n";
    return 0;
}
