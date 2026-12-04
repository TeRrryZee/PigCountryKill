#include "team/team_battle.h"

#include "core/logger.h"

namespace pig {

TeamBattleSession::TeamBattleSession() = default;

void TeamBattleSession::prepareMatch(uint64_t matchId,
                                     uint64_t masterSeed,
                                     AIPolicyKind aiKind,
                                     const CharacterPowerTable* powerTable,
                                     bool deterministicSearch,
                                     bool recordReplay) {
    matchId_    = matchId;
    masterSeed_ = masterSeed;
    phase_      = TeamSessionPhase::Betting;
    finalized_  = false;
    commentaryLog_.clear();
    lastReport_ = MatchFinalizationReport{};

    // 独立派生：抽将用 bettingSetupRng（instance = 1 避免与 BettingRound 内部 instance = 0 混用），解说用 commentaryRng
    std::mt19937_64 pickRng(deriveSubSeed(masterSeed, kRngDomainBetSetup, 1));
    picker_.pick(pickRng, redLineup_, blueLineup_, powerTable);

    betting_.startRound(redLineup_, blueLineup_, masterSeed, powerTable);
    commentaryRng_.seed(deriveSubSeed(masterSeed, kRngDomainCommentary, 0));

    // 配置统一 GameEngine(TeamBattle) + RAII unique_ptr<IAIPolicy>
    SearchBudget budget{};
    budget.deterministicMode = deterministicSearch;
    budget.maxMs = deterministicSearch ? 0 : 15;
    engine_.clearPlayerPolicies();
    engine_.setDefaultPolicy(createAIPolicy(aiKind, budget));

    MatchConfig cfg{};
    cfg.matchId             = matchId;
    cfg.mode                = MatchMode::TeamBattle;
    cfg.masterSeed          = masterSeed;
    cfg.playerCount         = 10;
    cfg.maxRounds           = 20;
    cfg.maxSteps            = 50000;
    cfg.useFixedCharacters  = true;
    cfg.useFixedTeamOrder   = true;
    cfg.recordReplay        = recordReplay;
    cfg.deterministicSearch = deterministicSearch;
    for (size_t i = 0; i < 5; ++i) {
        cfg.fixedCharacters[i]     = redLineup_[i];
        cfg.fixedCharacters[i + 5] = blueLineup_[i];
    }
    engine_.initMatch(cfg);
}

bool TeamBattleSession::tickBetting(double elapsedSec,
                                    std::vector<DanmakuMsg>& outDanmaku,
                                    std::vector<BetRecord>&  outNewBets) {
    if (phase_ != TeamSessionPhase::Betting) {
        outDanmaku.clear();
        outNewBets.clear();
        return false;
    }
    const bool stillOpen = betting_.tick(elapsedSec, outDanmaku, outNewBets);
    if (!stillOpen) {
        phase_ = TeamSessionPhase::Fighting;
    }
    return stillOpen;
}

void TeamBattleSession::finishBettingEarly() {
    if (phase_ == TeamSessionPhase::Betting) {
        betting_.finishEarly();
        phase_ = TeamSessionPhase::Fighting;
    }
}

PlayerBetOutcome TeamBattleSession::placePlayerBet(WalletJournal& wallet, BetChoice choice, int64_t stake) {
    PlayerBetOutcome out{};
    if (phase_ != TeamSessionPhase::Betting || !betting_.isOpenForPlayerBet()) {
        out.status  = TxStatus::InvalidStateTransition;
        out.message = betting_.hasPlayerBet() ? "本局已下注，禁止重复下注" : "当前已封盘，无法下注";
        return out;
    }

    const int32_t lockedOdds = betting_.odds().oddsTenthsFor(choice);
    if (lockedOdds < kMinOddsTenths) {
        out.status  = TxStatus::InvalidAmount;
        out.message = "无效的押注方向";
        return out;
    }

    const uint64_t txId = wallet.allocateTxId();
    const TxStatus st = wallet.lockBet(txId, matchId_, choice, stake, lockedOdds);
    out.status           = st;
    out.txId             = txId;
    out.lockedOddsTenths = lockedOdds;

    if (st != TxStatus::Ok) {
        switch (st) {
            case TxStatus::InsufficientBalance: out.message = "猪猪币余额不足"; break;
            case TxStatus::ExceedsLimit:        out.message = "超出单注派彩或账户余额上限"; break;
            case TxStatus::InvalidAmount:       out.message = "下注额需不低于 100 币"; break;
            case TxStatus::CorruptJournal:      out.message = "账本异常已锁定，请先排查备份文件"; break;
            case TxStatus::IoError:             out.message = "账本落盘失败，已回滚本次操作"; break;
            default:                            out.message = "无法锁定下注"; break;
        }
        return out;
    }

    // 仅在 WAL 落盘成功后登记到 BettingRound 并触发赔率重算
    betting_.recordLockedPlayerBet(choice, stake, lockedOdds);
    out.message = "下注锁定成功";
    return out;
}

TxStatus TeamBattleSession::abortAndRefundIfLocked(WalletJournal& wallet, RefundReason reason) {
    if (finalized_ || matchId_ == 0) return TxStatus::Ok;
    const MatchEscrow* esc = wallet.findEscrow(matchId_);
    if (!esc || esc->state != MatchEscrowState::Locked) {
        return TxStatus::Ok;
    }
    const TxStatus st = wallet.refundBet(wallet.allocateTxId(), matchId_, reason);
    if (st == TxStatus::Ok) {
        finalized_ = true;
        phase_     = TeamSessionPhase::Settled;
    }
    return st;
}

CommandResult TeamBattleSession::stepBattle(std::vector<std::string>* outNewCommentary) {
    if (outNewCommentary) outNewCommentary->clear();
    if (phase_ == TeamSessionPhase::Betting) {
        finishBettingEarly();
    }

    CommandResult res = engine_.step();
    const GameState& st = engine_.state();

    for (const auto& ev : res.events) {
        if (ev.type == EventType::Draw || ev.type == EventType::Discard) continue;

        PigCharacter actorChar = CHAR_NONE;
        std::string actorLabel;
        if (ev.actor.has_value() && st.isValidPlayer(*ev.actor)) {
            const PlayerState& p = st.player(*ev.actor);
            actorChar  = p.character;
            actorLabel = std::string(teamName(p.team)) + "#" + std::to_string(p.id) + " " + charName(p.character);
        }

        std::string targetLabel;
        if (ev.target.has_value() && st.isValidPlayer(*ev.target)) {
            const PlayerState& p = st.player(*ev.target);
            targetLabel = std::string(teamName(p.team)) + "#" + std::to_string(p.id) + " " + charName(p.character);
        }

        const std::string line = commentary_.generate(ev, actorChar, actorLabel, targetLabel, commentaryRng_);
        if (!line.empty()) {
            commentaryLog_.push_back(line);
            if (commentaryLog_.size() > 600) {
                commentaryLog_.erase(commentaryLog_.begin(), commentaryLog_.begin() + 100);
            }
            if (outNewCommentary) outNewCommentary->push_back(line);
        }
    }

    return res;
}

MatchFinalizationReport TeamBattleSession::finalizeMatch(WalletJournal& wallet,
                                                         StatsStore& statsStore,
                                                         const std::string& dataDir) {
    if (finalized_) {
        MatchFinalizationReport dup = lastReport_;
        dup.alreadyFinalized = true;
        return dup;
    }

    MatchFinalizationReport rep{};
    const MatchResult& mr = engine_.result();
    rep.abortedByStepCap  = (mr.termination == MatchTermination::AbortedByStepCap);
    rep.settleRecords     = SettlementManager::settleBets(mr, betting_.allBets());
    rep.title             = SettlementManager::generateTitle(mr, commentaryLog_, commentaryRng_);

    const MatchEscrow* esc = wallet.findEscrow(matchId_);
    if (esc && esc->state == MatchEscrowState::Locked) {
        if (rep.abortedByStepCap) {
            Logger::instance().log(LogLevel::Error, "TeamBattle",
                                   "Match " + std::to_string(matchId_) +
                                   " aborted by step cap; issuing full refund and excluding from stats");
            rep.walletTxStatus = wallet.refundBet(wallet.allocateTxId(), matchId_, RefundReason::AbortedByStepCap);
            rep.playerRefunded = (rep.walletTxStatus == TxStatus::Ok);
            rep.playerPayout   = rep.playerRefunded ? esc->stake : 0;
        } else {
            int64_t payout = 0;
            bool won = false;
            for (const auto& sr : rep.settleRecords) {
                if (sr.gamblerId == 0) {
                    payout = sr.payout;
                    won    = sr.won;
                    break;
                }
            }
            const uint32_t flags = (mr.isDraw ? 0x10U : 0U) | static_cast<uint32_t>(mr.winnerTeam);
            rep.walletTxStatus = wallet.settleBet(wallet.allocateTxId(), matchId_, payout, flags);
            rep.playerPayout   = (rep.walletTxStatus == TxStatus::Ok) ? payout : 0;
            rep.playerWon      = won;
        }
    } else {
        rep.walletTxStatus = TxStatus::Ok;
    }

    // 仅非熔断正常/轮限终局写入版本化胜率统计
    if (!rep.abortedByStepCap) {
        rep.statsRecorded = statsStore.recordMatch(mr);
        if (rep.statsRecorded && !dataDir.empty()) {
            statsStore.save(dataDir);
        }
    }

    finalized_  = true;
    phase_      = TeamSessionPhase::Settled;
    lastReport_ = rep;
    return rep;
}

} // namespace pig
