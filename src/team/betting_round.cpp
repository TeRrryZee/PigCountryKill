#include "team/betting_round.h"

#include <algorithm>
#include <cmath>

namespace pig {

namespace {

int64_t randVirtualStake(std::mt19937_64& rng) {
    // 12 名 AI 赌徒仅使用纯局内虚拟筹码 [2000, 5000]（不写入 WAL，不与玩家账户互通）
    return static_cast<int64_t>(randRangeInt(rng, 2000, 5000));
}

BetChoice randRedBlue(std::mt19937_64& rng) {
    return (randBounded(rng, 2) == 0) ? BetChoice::Red : BetChoice::Blue;
}

BetChoice oppChoice(BetChoice c) {
    if (c == BetChoice::Red) return BetChoice::Blue;
    if (c == BetChoice::Blue) return BetChoice::Red;
    return BetChoice::Draw;
}

} // namespace

BettingRound::BettingRound() = default;

bool BettingRound::hasChar(const std::array<PigCharacter, 5>& team, PigCharacter c) {
    for (PigCharacter x : team) {
        if (x == c) return true;
    }
    return false;
}

int BettingRound::quickPower(const std::array<PigCharacter, 5>& team) {
    int p = 0;
    for (PigCharacter c : team) {
        p += charBaseHp(c);
    }
    return p;
}

void BettingRound::startRound(const std::array<PigCharacter, 5>& red,
                              const std::array<PigCharacter, 5>& blue,
                              uint64_t masterSeed,
                              const CharacterPowerTable* powerTable) {
    redTeam_  = red;
    blueTeam_ = blue;
    odds_.calculate(redTeam_, blueTeam_, powerTable);

    // 独立派生：bettingSetupRng + 12 个独立 gamblerRng[0..11]
    setupRng_.seed(deriveSubSeed(masterSeed, kRngDomainBetSetup, 0));
    for (size_t g = 0; g < kMaxGamblers; ++g) {
        gamblerRng_[g].seed(deriveSubSeed(masterSeed, kRngDomainGambler, g));
    }

    bets_.clear();
    allDanmaku_.clear();
    schedule_.clear();
    nextScheduleIdx_ = 0;
    playerBetIndex_  = -1;
    elapsedSec_      = 0.0;
    finished_        = false;
    playerBetPlaced_ = false;

    // 决定 5..12 个特殊赌徒，补足普通赌徒至 12 人
    const int specialCount = randRangeInt(setupRng_, 5, 12);
    std::array<GamblerType, kMaxGamblers> specialPool = {
        GamblerType::Xueba,    GamblerType::Xuezha,  GamblerType::HR,
        GamblerType::Suguan,   GamblerType::Fudao,   GamblerType::Moyu,
        GamblerType::Leziren,  GamblerType::Panguan, GamblerType::Xuanxue,
        GamblerType::Cuicui,   GamblerType::Xiaozu,  GamblerType::Xuezhang
    };
    deterministicShuffle(setupRng_, specialPool);

    std::array<GamblerType, kMaxGamblers> lineup{};
    for (int i = 0; i < static_cast<int>(kMaxGamblers); ++i) {
        lineup[static_cast<size_t>(i)] =
            (i < specialCount) ? specialPool[static_cast<size_t>(i)] : GamblerType::Normal;
    }
    deterministicShuffle(setupRng_, lineup);

    // 预先用 bettingSetupRng 生成全部 12 人的计划出场时间（保证不依赖 tick 步长）
    double t = 1.0 + static_cast<double>(randBounded(setupRng_, 200)) / 100.0; // 1.0..2.99s
    for (size_t i = 0; i < kMaxGamblers; ++i) {
        ScheduledGambler sg{};
        sg.slot          = static_cast<int32_t>(i);
        sg.type          = lineup[i];
        sg.appearTimeSec = std::min(t, kAiGamblerCutoffSec);
        schedule_.push_back(sg);

        // 下位间隔 2.5..3.5s，使 12 人自然铺满 0..40s
        t += 2.5 + static_cast<double>(randBounded(setupRng_, 101)) / 100.0;
    }
}

bool BettingRound::tick(double elapsedSec,
                        std::vector<DanmakuMsg>& outDanmaku,
                        std::vector<BetRecord>&  outNewBets) {
    outDanmaku.clear();
    outNewBets.clear();
    if (finished_) return false;

    elapsedSec_ = std::max(elapsedSec_, elapsedSec);

    while (nextScheduleIdx_ < schedule_.size() &&
           elapsedSec_ >= schedule_[nextScheduleIdx_].appearTimeSec) {
        const ScheduledGambler& sg = schedule_[nextScheduleIdx_];
        const int32_t gid = static_cast<int32_t>(nextScheduleIdx_) + 1;

        BetRecord bet = makeGamblerBet(gid, sg);
        bets_.push_back(bet);
        outNewBets.push_back(bet);

        DanmakuMsg dm{};
        dm.timestamp = sg.appearTimeSec;
        dm.speaker   = bet.name;
        dm.text      = bet.danmaku;
        dm.gamblerId = gid;
        dm.choice    = bet.choice;
        outDanmaku.push_back(dm);
        allDanmaku_.push_back(dm);

        odds_.updateOdds(totalRedBets(), totalBlueBets());
        ++nextScheduleIdx_;
    }

    if (elapsedSec_ >= kBettingWindowSec) {
        elapsedSec_ = kBettingWindowSec;
        finished_ = true;
        return false;
    }
    return true;
}

void BettingRound::finishEarly() {
    finished_ = true;
}

bool BettingRound::recordLockedPlayerBet(BetChoice choice, int64_t amount, int32_t lockedOddsTenths) {
    if (finished_ || playerBetPlaced_) return false;
    if (choice != BetChoice::Red && choice != BetChoice::Blue && choice != BetChoice::Draw) {
        return false;
    }
    if (amount < kMinStake || lockedOddsTenths < kMinOddsTenths) return false;

    playerBetPlaced_ = true;
    BetRecord bet{};
    bet.gamblerId        = 0;
    bet.gamblerSlot      = -1;
    bet.type             = GamblerType::Normal;
    bet.choice           = choice;
    bet.amount           = amount;
    bet.lockedOddsTenths = lockedOddsTenths;
    bet.name             = "玩家";
    bet.danmaku          = "";

    playerBetIndex_ = static_cast<int32_t>(bets_.size());
    bets_.push_back(bet);

    // 仅红/蓝方向进入赔率奖池；平局保持 5.0x 固定
    odds_.updateOdds(totalRedBets(), totalBlueBets());
    return true;
}

int64_t BettingRound::totalRedBets() const {
    int64_t sum = 0;
    for (const auto& b : bets_) {
        if (b.choice == BetChoice::Red) sum += b.amount;
    }
    return sum;
}

int64_t BettingRound::totalBlueBets() const {
    int64_t sum = 0;
    for (const auto& b : bets_) {
        if (b.choice == BetChoice::Blue) sum += b.amount;
    }
    return sum;
}

int64_t BettingRound::totalDrawBets() const {
    int64_t sum = 0;
    for (const auto& b : bets_) {
        if (b.choice == BetChoice::Draw) sum += b.amount;
    }
    return sum;
}

double BettingRound::remainingSec() const {
    if (finished_) return 0.0;
    return std::max(0.0, kBettingWindowSec - elapsedSec_);
}

const BetRecord* BettingRound::playerBetRecord() const {
    if (playerBetIndex_ < 0 || static_cast<size_t>(playerBetIndex_) >= bets_.size()) {
        return nullptr;
    }
    return &bets_[static_cast<size_t>(playerBetIndex_)];
}

BetRecord BettingRound::makeGamblerBet(int32_t gamblerId, const ScheduledGambler& sg) {
    std::mt19937_64& rng = gamblerRng_[static_cast<size_t>(sg.slot)];
    switch (sg.type) {
        case GamblerType::Xueba:    return betXueba(gamblerId, sg.slot, rng);
        case GamblerType::Xuezha:   return betXuezha(gamblerId, sg.slot, rng);
        case GamblerType::HR:       return betHR(gamblerId, sg.slot, rng);
        case GamblerType::Suguan:   return betSuguan(gamblerId, sg.slot, rng);
        case GamblerType::Fudao:    return betFudao(gamblerId, sg.slot, rng);
        case GamblerType::Moyu:     return betMoyu(gamblerId, sg.slot, rng);
        case GamblerType::Leziren:  return betLeziren(gamblerId, sg.slot, rng);
        case GamblerType::Panguan:  return betPanguan(gamblerId, sg.slot, rng);
        case GamblerType::Xuanxue:  return betXuanxue(gamblerId, sg.slot, sg.appearTimeSec, rng);
        case GamblerType::Cuicui:   return betCuicui(gamblerId, sg.slot, rng);
        case GamblerType::Xiaozu:   return betXiaozu(gamblerId, sg.slot, rng);
        case GamblerType::Xuezhang: return betXuezhang(gamblerId, sg.slot, rng);
        case GamblerType::Normal:
        default:                    return makeNormalBet(gamblerId, sg.slot, rng);
    }
}

BetRecord BettingRound::makeNormalBet(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Normal;
    b.name        = "路人" + std::to_string(id);
    b.amount      = randVirtualStake(rng);

    const int rpBase = quickPower(redTeam_);
    const int bpBase = quickPower(blueTeam_);
    const int rp = rpBase * (85 + static_cast<int>(randBounded(rng, 31)));
    const int bp = bpBase * (85 + static_cast<int>(randBounded(rng, 31)));

    if (rp > bp) b.choice = BetChoice::Red;
    else if (bp > rp) b.choice = BetChoice::Blue;
    else b.choice = randRedBlue(rng);

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    const char* side = (b.choice == BetChoice::Red) ? "红队" : "蓝队";
    b.danmaku = std::string("我觉得") + side + "赢面大，押" + std::to_string(b.amount) + "币";
    return b;
}

BetRecord BettingRound::betXueba(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Xueba;
    b.name        = "学霸";
    b.amount      = randVirtualStake(rng);

    auto score = [](const std::array<PigCharacter, 5>& t) {
        int s = 0;
        for (PigCharacter c : t) {
            const CharacterDef& d = charDef(c);
            s += d.baseHp * 3 + d.skillCount * 2 - d.negLockCount * 5;
            if (c == CHAR_QIMO) s += 10;
            if (c == CHAR_KUNKUN) s -= 5;
        }
        return s;
    };

    const int rs = score(redTeam_);
    const int bs = score(blueTeam_);
    if (rs > bs) {
        b.choice  = BetChoice::Red;
        b.danmaku = "我推演过了，红队期望胜率更高。";
    } else if (bs > rs) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "蓝队整体模型更优，数据不会说谎。";
    } else {
        b.choice  = randRedBlue(rng);
        b.danmaku = (b.choice == BetChoice::Red) ? "双方期望接近，模型微弱偏红。"
                                                 : "双方期望接近，模型微弱偏蓝。";
    }

    if (randBounded(rng, 20) == 0) {
        b.choice  = BetChoice::Draw;
        b.danmaku = "小概率事件值得一搏，押平。";
    }

    if (b.choice != BetChoice::Draw) {
        const auto& opp = (b.choice == BetChoice::Red) ? blueTeam_ : redTeam_;
        if (hasChar(opp, CHAR_QIMO))   b.danmaku += " 注意，抱佛脚过牌是超模的。";
        if (hasChar(opp, CHAR_KUNKUN)) b.danmaku += " 有困困猪的队后期缺防御牌。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betXuezha(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Xuezha;
    b.name        = "学渣";
    b.amount      = randVirtualStake(rng);

    const int lucky = randRangeInt(rng, 1, 13);
    const int redStrokes  = quickPower(redTeam_);
    const int blueStrokes = quickPower(blueTeam_);
    const int r  = redStrokes % lucky;
    const int bl = blueStrokes % lucky;

    if (r < bl) {
        b.choice  = BetChoice::Red;
        b.danmaku = "红队笔画总和除以" + std::to_string(lucky) + "余数更小，必赢。";
    } else if (bl < r) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "蓝队笔画对" + std::to_string(lucky) + "取余更优，稳了。";
    } else {
        b.choice  = randRedBlue(rng);
        b.danmaku = "余数相等，看直觉了。";
    }

    if (odds_.drawOddsTenths() >= 50 && randBounded(rng, 10) < 3) {
        b.choice  = BetChoice::Draw;
        b.danmaku = "这把平局，直觉。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betHR(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::HR;
    b.name        = "资深HR";
    b.amount      = randVirtualStake(rng);

    const bool redDg  = hasChar(redTeam_, CHAR_DAGONG);
    const bool blueDg = hasChar(blueTeam_, CHAR_DAGONG);
    if (redDg && blueDg) {
        b.choice  = (quickPower(redTeam_) >= quickPower(blueTeam_)) ? BetChoice::Red : BetChoice::Blue;
        b.danmaku = "两边都有打工猪，简历都筛了，看综合素质吧。";
    } else if (redDg) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "红队有打工猪？加班到猝死的简历直接筛掉。";
    } else if (blueDg) {
        b.choice  = BetChoice::Red;
        b.danmaku = "蓝队有打工猪，这简历我先筛了。";
    } else {
        b.choice  = (quickPower(redTeam_) >= quickPower(blueTeam_)) ? BetChoice::Red : BetChoice::Blue;
        b.danmaku = "综合评估，体力值更高的一方更稳定。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betSuguan(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Suguan;
    b.name        = "宿管大叔";
    b.amount      = randVirtualStake(rng);

    auto activeCount = [](const std::array<PigCharacter, 5>& t) {
        int n = 0;
        for (PigCharacter c : t) {
            if (c == CHAR_TIANYU || c == CHAR_YUQIU || c == CHAR_QINGZHONG ||
                c == CHAR_JIAXIN || c == CHAR_DAOYUAN || c == CHAR_EE || c == CHAR_ZAOBA) {
                ++n;
            }
        }
        return n;
    };

    const int ra = activeCount(redTeam_);
    const int ba = activeCount(blueTeam_);
    if (ra > ba) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "红队主动技能太多，花里胡哨的，到点熄灯！";
    } else if (ba > ra) {
        b.choice  = BetChoice::Red;
        b.danmaku = "蓝队技能多=熬夜打游戏，不稳。红队老实。";
    } else if (hasChar(redTeam_, CHAR_KUNKUN)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "困困猪在红队，一看就作息规律。";
    } else if (hasChar(blueTeam_, CHAR_KUNKUN)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "困困猪在蓝队，睡得早就是好。";
    } else {
        b.choice  = randRedBlue(rng);
        b.danmaku = "都差不多，随便押。";
    }

    const auto& chosenTeam = (b.choice == BetChoice::Red) ? redTeam_ : blueTeam_;
    if (hasChar(chosenTeam, CHAR_QIMO)) {
        b.choice  = oppChoice(b.choice);
        b.danmaku = "期末猪临时抱佛脚，做不出好局，押对面。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betFudao(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Fudao;
    b.name        = "辅导员";
    b.amount      = randVirtualStake(rng);

    if (hasChar(redTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "脆皮猪爆金币太吵了，影响班级和谐，押蓝队。";
    } else if (hasChar(blueTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "脆皮猪那个爆金币太危险了，押红队安全。";
    } else if (hasChar(redTeam_, CHAR_DAOYUAN)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "导员猪的请假条能稳住局势，我相信组织。";
    } else if (hasChar(blueTeam_, CHAR_DAOYUAN)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "导员猪有组织纪律性，能控场。";
    } else {
        b.choice  = (quickPower(redTeam_) >= quickPower(blueTeam_)) ? BetChoice::Red : BetChoice::Blue;
        b.danmaku = "求稳，押体力值高的。双方注意安全友谊第一。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betMoyu(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Moyu;
    b.name        = "摸鱼学大师";
    b.amount      = randVirtualStake(rng);

    if (hasChar(redTeam_, CHAR_DAGONG)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "打工是不可能打工的，红队有打工猪，押对面。";
    } else if (hasChar(blueTeam_, CHAR_DAGONG)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "蓝队的打工猪会自己猝死，押红队躺赢。";
    } else if (hasChar(redTeam_, CHAR_QINGZHONG)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "轻重猪在红队，能发能拆，抱大腿省心。";
    } else if (hasChar(blueTeam_, CHAR_QINGZHONG)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "轻重猪一举手，输赢全看他。";
    } else {
        int redBig = 0, blueBig = 0;
        for (int i = 0; i < 5; ++i) {
            if (charBaseHp(redTeam_[static_cast<size_t>(i)]) >= 4) ++redBig;
            if (charBaseHp(blueTeam_[static_cast<size_t>(i)]) >= 4) ++blueBig;
        }
        b.choice  = (redBig >= blueBig) ? BetChoice::Red : BetChoice::Blue;
        b.danmaku = "这队操作要求少，牌多不用动脑。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betLeziren(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Leziren;
    b.name        = "乐子人";
    b.amount      = std::min<int64_t>(5000, randVirtualStake(rng) + 500);

    if (hasChar(redTeam_, CHAR_YUQIU)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "有羽球猪！扣杀——哦下网了，哈哈哈哈！";
    } else if (hasChar(blueTeam_, CHAR_YUQIU)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "羽球猪在蓝队！又菜又爱玩，看下网能笑一天。";
    } else if (hasChar(redTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "碰他！碰脆皮！我要看爆金币！";
    } else if (hasChar(blueTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "红队快打脆皮！爆金币全场最佳！";
    } else if (hasChar(redTeam_, CHAR_EE) && hasChar(redTeam_, CHAR_TIANYU)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "美食区UP主联动了！饿饿猪+舔芋猪，重注红队！";
    } else if (hasChar(blueTeam_, CHAR_EE) && hasChar(blueTeam_, CHAR_TIANYU)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "蓝队美食组合！舔芋+干饭，节目效果拉满！";
    } else {
        b.choice  = randRedBlue(rng);
        b.danmaku = "没乐子，随便押。这把看点不足啊。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betPanguan(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Panguan;
    b.name        = "赛博判官";
    b.amount      = randVirtualStake(rng);

    auto moralScore = [](const std::array<PigCharacter, 5>& t) {
        int s = 0;
        for (PigCharacter c : t) {
            switch (c) {
                case CHAR_TIANYU:  s += 8;  break;
                case CHAR_DAOYUAN: s += 10; break;
                case CHAR_DAGONG:  s += 5;  break;
                case CHAR_CUIPI:   s -= 5;  break;
                case CHAR_YUQIU:   s += 3;  break;
                case CHAR_QIMO:    s += 4;  break;
                default:           s += 5;  break;
            }
        }
        return s;
    };

    const int rs = moralScore(redTeam_);
    const int bs = moralScore(blueTeam_);
    if (rs >= bs) {
        b.choice  = BetChoice::Red;
        b.danmaku = "经审理，红队道德总分更高。本院宣判：红队胜诉。";
    } else {
        b.choice  = BetChoice::Blue;
        b.danmaku = "蓝队道德指数占优，本院宣判：蓝队胜诉。";
    }

    if (hasChar(redTeam_, CHAR_CUIPI) || hasChar(blueTeam_, CHAR_CUIPI)) {
        b.danmaku += " 脆皮猪有爆金币前科，减分。";
    }
    if (hasChar(redTeam_, CHAR_DAGONG) || hasChar(blueTeam_, CHAR_DAGONG)) {
        b.danmaku += " 打工猪存在被迫加班情节，同情分+10。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betXuanxue(int32_t id, int32_t slot, double scheduledSec, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Xuanxue;
    b.name        = "玄学博主";
    b.amount      = randVirtualStake(rng);

    const int sec = static_cast<int>(std::floor(scheduledSec)) % 60;
    const int r = sec % 3;
    if (r == 0) {
        if (randBounded(rng, 3) == 0) {
            b.choice  = BetChoice::Draw;
            b.danmaku = "宜守不宜攻，大师刚起卦，押平。";
        } else {
            b.choice  = BetChoice::Red;
            b.danmaku = "今日火象大旺，红属火，红队稳。";
        }
    } else if (r == 1) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "水逆退散，蓝属水，这把蓝队。";
    } else {
        if (randBounded(rng, 2) == 0) {
            b.choice  = BetChoice::Draw;
            b.danmaku = "押平，懂的都懂，不懂别问。";
        } else {
            b.choice  = randRedBlue(rng);
            b.danmaku = "水晶球显示这方赢，粉丝信我。";
        }
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betCuicui(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Cuicui;
    b.name        = "脆脆鲨";
    b.amount      = randVirtualStake(rng);

    if (hasChar(redTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "别选脆皮！别选脆皮！红队有脆皮，我押蓝队。";
    } else if (hasChar(blueTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "脆皮在蓝队，太吓人了，红队安全。";
    } else {
        int redHeal = 0, blueHeal = 0;
        for (int i = 0; i < 5; ++i) {
            const PigCharacter rc = redTeam_[static_cast<size_t>(i)];
            const PigCharacter bc = blueTeam_[static_cast<size_t>(i)];
            if (rc == CHAR_TIANYU || rc == CHAR_DAOYUAN) ++redHeal;
            if (bc == CHAR_TIANYU || bc == CHAR_DAOYUAN) ++blueHeal;
        }
        if (redHeal > blueHeal) {
            b.choice  = BetChoice::Red;
            b.danmaku = "脆皮不在，红队奶妈多，值得信赖。";
        } else if (blueHeal > redHeal) {
            b.choice  = BetChoice::Blue;
            b.danmaku = "蓝队奶妈多，这把放心了。";
        } else {
            b.choice  = (quickPower(redTeam_) >= quickPower(blueTeam_)) ? BetChoice::Red : BetChoice::Blue;
            b.danmaku = "没有脆皮，太幸福了，随便押。";
        }
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betXiaozu(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Xiaozu;
    b.name        = "小组作业搭子";
    b.amount      = randVirtualStake(rng);

    int redVotes = 0, blueVotes = 0, drawVotes = 0;
    for (const auto& prev : bets_) {
        if (prev.gamblerId == 0) continue;
        if (prev.choice == BetChoice::Draw) ++drawVotes;
        else if (prev.choice == BetChoice::Red) ++redVotes;
        else if (prev.choice == BetChoice::Blue) ++blueVotes;
    }

    // 修复 B-15：使用强类型 BetChoice，押平局分支显式设置 BetChoice::Draw，无未初始化字段
    if (redVotes > blueVotes && redVotes > drawVotes) {
        b.choice  = BetChoice::Red;
        b.danmaku = "大家都押红？跟他准没错。";
    } else if (blueVotes > redVotes && blueVotes > drawVotes) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "多数人押蓝，随大流。";
    } else if (drawVotes > 0 && drawVotes >= redVotes && drawVotes >= blueVotes) {
        b.choice  = BetChoice::Draw;
        b.danmaku = "这么多人押平？跟了。";
    } else {
        b.choice  = randRedBlue(rng);
        b.danmaku = "票数差不多……凭感觉吧。";
    }

    for (const auto& prev : bets_) {
        if (prev.type == GamblerType::Xueba) {
            b.danmaku += " 学霸押这方，跟他没错。";
            break;
        }
        if (prev.type == GamblerType::HR) {
            b.danmaku += " HR眼光毒，职场人不会错。";
            break;
        }
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

BetRecord BettingRound::betXuezhang(int32_t id, int32_t slot, std::mt19937_64& rng) {
    BetRecord b{};
    b.gamblerId   = id;
    b.gamblerSlot = slot;
    b.type        = GamblerType::Xuezhang;
    b.name        = "毕业学长";
    b.amount      = std::min<int64_t>(5000, randVirtualStake(rng) + 600);

    const int rp = quickPower(redTeam_);
    const int bp = quickPower(blueTeam_);

    if (hasChar(redTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Red;
        b.danmaku = "红队有脆皮猪？我就押红队，社会就是这样，逆风投才能暴富。";
    } else if (hasChar(blueTeam_, CHAR_CUIPI)) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "蓝队的脆皮猪是隐患，偏押这方。";
    } else if (rp < bp) {
        b.choice  = BetChoice::Red;
        b.danmaku = "红队战力低？我就押红队。这队悬，但赢了赚翻。";
    } else if (bp < rp) {
        b.choice  = BetChoice::Blue;
        b.danmaku = "我押蓝，但蓝队可能翻车。";
    } else {
        b.choice  = randRedBlue(rng);
        b.danmaku = "两边差不多，随便押。社会就是这样，赌一把。";
    }

    const auto& chosenTeam = (b.choice == BetChoice::Red) ? redTeam_ : blueTeam_;
    if (hasChar(chosenTeam, CHAR_DAGONG)) {
        b.danmaku += " 打工猪的猝死是隐患，偏押这方。";
    }

    b.lockedOddsTenths = odds_.oddsTenthsFor(b.choice);
    return b;
}

} // namespace pig
