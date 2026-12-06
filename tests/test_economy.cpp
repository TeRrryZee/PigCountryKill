#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "core/logger.h"
#include "core/state_hash.h"
#include "core/versions.h"
#include "team/betting_round.h"
#include "team/betting_system.h"
#include "team/commentary.h"
#include "team/settlement.h"
#include "team/team_battle.h"
#include "team/wallet_journal.h"
#include "tests/test_harness.h"

namespace {

using namespace pig;

std::string makeTempDir(const std::string& tag) {
#ifdef _WIN32
    const uint64_t pid = static_cast<uint64_t>(GetCurrentProcessId());
#else
    const uint64_t pid = static_cast<uint64_t>(::getpid());
#endif
    const std::filesystem::path base =
        std::filesystem::temp_directory_path() / ("pig_v2_test_" + std::to_string(pid) + "_" + tag);
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    std::filesystem::create_directories(base, ec);
    return base.u8string();
}

std::vector<uint8_t> readFileRawBytes(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) return {};
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void cleanupDir(const std::string& dir) {
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::u8path(dir), ec);
}

void testJournalFrameCodecAndCrc() {
    JournalRecord rec{};
    rec.magic           = kWalletJournalMagic;
    rec.walletSchemaVer = static_cast<uint16_t>(WALLET_SCHEMA_VERSION);
    rec.recordType      = WalletTxType::BetLock;
    rec.seqNo           = 42;
    rec.txId            = 0x0102030405060708ULL;
    rec.matchId         = 99999ULL;
    rec.amount          = 123456789LL;
    rec.auxA            = 23;
    rec.auxB            = static_cast<uint32_t>(BetChoice::Blue);

    std::array<uint8_t, kWalletFrameSize> frame{};
    encodeJournalFrame(rec, frame);

    // 验证严格小端序字节排布
    PIG_CHECK(frame[0] == 0x4A && frame[1] == 0x47 && frame[2] == 0x49 && frame[3] == 0x50,
              "magic must be little-endian 0x5049474A");
    PIG_CHECK(frame[4] == 1 && frame[5] == 0, "walletSchemaVer must be LE 1");
    PIG_CHECK(frame[6] == 3 && frame[7] == 0, "recordType BetLock must be LE 3");
    PIG_CHECK(frame[8] == 42 && frame[9] == 0, "seqNo must be LE 42");
    PIG_CHECK(frame[16] == 0x08 && frame[23] == 0x01, "txId must be strict little-endian");
    for (size_t i = 48; i < 60; ++i) {
        PIG_CHECK(frame[i] == 0, "reserved bytes [48..59] must be zero");
    }

    JournalRecord decoded{};
    uint32_t computedCrc = 0;
    PIG_CHECK(decodeJournalFrame(frame, decoded, &computedCrc), "valid frame must decode cleanly");
    PIG_CHECK(decoded.seqNo == rec.seqNo && decoded.txId == rec.txId &&
              decoded.matchId == rec.matchId && decoded.amount == rec.amount &&
              decoded.auxA == rec.auxA && decoded.auxB == rec.auxB &&
              decoded.crc32 == computedCrc,
              "decoded fields must round-trip identically");

    // 翻转 64 字节中任意一位都必须被 CRC/magic/保留位检出
    for (size_t byteIdx = 0; byteIdx < kWalletFrameSize; ++byteIdx) {
        auto mutated = frame;
        mutated[byteIdx] ^= 0x01U;
        JournalRecord bad{};
        PIG_CHECK(!decodeJournalFrame(mutated, bad),
                  "single-bit corruption at byte " + std::to_string(byteIdx) + " must fail decode");
    }
}

void testOddsAndIntegerPayoutMath() {
    OddsCalculator calc;
    const std::array<PigCharacter, 5> red  = {CHAR_DAOYUAN, CHAR_TIANYU, CHAR_QINGZHONG, CHAR_JIAHAO, CHAR_JIAXIN};
    const std::array<PigCharacter, 5> blue = {CHAR_CUIPI, CHAR_QIMO, CHAR_YUQIU, CHAR_EE, CHAR_DAGONG};
    const auto legacy = CharacterPowerTable::legacyFormula();
    calc.calculate(red, blue, &legacy);

    PIG_CHECK(calc.redPower() > calc.bluePower(), "stronger team must have higher power");
    PIG_CHECK(calc.redOddsTenths() < calc.blueOddsTenths(), "stronger team must have lower initial odds");
    PIG_CHECK(calc.redOddsTenths() >= kMinOddsTenths && calc.redOddsTenths() <= kMaxOddsTenths,
              "red odds within [11, 45]");
    PIG_CHECK(calc.blueOddsTenths() >= kMinOddsTenths && calc.blueOddsTenths() <= kMaxOddsTenths,
              "blue odds within [11, 45]");
    PIG_CHECK(calc.drawOddsTenths() == kDrawOddsTenths, "draw odds fixed at 50 (5.0x)");

    // 奖池平滑与单调性验证
    const int32_t redInit  = calc.redOddsTenths();
    const int32_t blueInit = calc.blueOddsTenths();
    calc.updateOdds(0, 0);
    PIG_CHECK(calc.redOddsTenths() == redInit && calc.blueOddsTenths() == blueInit,
              "zero bets must keep initial odds");

    calc.updateOdds(20000, 0);
    PIG_CHECK(calc.redOddsTenths() <= redInit && calc.blueOddsTenths() >= blueInit,
              "heavy red pool must lower red odds and raise blue odds");
    PIG_CHECK(calc.redOddsTenths() >= kMinOddsTenths && calc.blueOddsTenths() <= kMaxOddsTenths,
              "updated odds clamped to [11, 45]");

    // 纯整数派彩向下取整（无浮点误差）
    PIG_CHECK(OddsCalculator::computePayout(1000, 18) == 1800, "1000 * 1.8 = 1800");
    PIG_CHECK(OddsCalculator::computePayout(1001, 18) == 1801, "floor(1001 * 18 / 10) = 1801");
    PIG_CHECK(OddsCalculator::computePayout(333, 13) == 432, "floor(333 * 13 / 10) = 432");
    PIG_CHECK(OddsCalculator::computePayout(2000, 50) == 10000, "2000 * 5.0 = 10000");
    PIG_CHECK(OddsCalculator::computePayout(30000000LL, 50) == kMaxPayoutCap, "payout capped at 50,000,000");

    // 余额溢出与单注派彩上限保护
    const int64_t nearMaxBal = kMaxBalance - 500LL;
    const int64_t maxStakeDraw = OddsCalculator::maxAllowedStake(nearMaxBal, 50);
    PIG_CHECK(maxStakeDraw == 125LL, "near max balance, max stake at 5.0x is 125 (net gain 500)");
    const int64_t afterWin = nearMaxBal - maxStakeDraw + OddsCalculator::computePayout(maxStakeDraw, 50);
    PIG_CHECK(afterWin <= kMaxBalance, "winning at maxAllowedStake must never exceed kMaxBalance");
    PIG_CHECK(OddsCalculator::maxAllowedStake(kMaxBalance, 18) == 0, "at kMaxBalance maxAllowedStake must be 0");

    const int64_t richBal = 200000000LL;
    const int64_t maxStakeCap = OddsCalculator::maxAllowedStake(richBal, 50);
    PIG_CHECK(maxStakeCap == 10000000LL, "at 5.0x max stake capped at 10,000,000 for 50M payout cap");
    PIG_CHECK(OddsCalculator::computePayout(maxStakeCap, 50) == kMaxPayoutCap,
              "maxAllowedStake achieves full guaranteed payout");
}

void testWalletFsmIdempotencyReliefAndFaultRollback() {
    const std::string dir = makeTempDir("wallet_fsm");

    WalletJournal wal;
    const auto openRep = wal.open(dir);
    PIG_CHECK(openRep.status == JournalOpenStatus::CreatedFresh, "fresh WAL should be CreatedFresh");
    PIG_CHECK(wal.balance() == kDefaultBalance, "fresh balance must be 10000");

    // 正常锁单
    const uint64_t lockTx = wal.allocateTxId();
    PIG_CHECK(wal.lockBet(lockTx, 101, BetChoice::Red, 2000, 18) == TxStatus::Ok, "lockBet succeeds");
    PIG_CHECK(wal.balance() == 8000, "balance deducted to 8000");
    PIG_CHECK(wal.activeEscrowCount() == 1, "one active escrow");

    // 重复 txId 幂等忽略（零改余额、零增帧）
    const uint64_t seqBeforeDup = wal.lastSeqNo();
    PIG_CHECK(wal.lockBet(lockTx, 101, BetChoice::Red, 2000, 18) == TxStatus::DuplicateIgnored,
              "duplicate txId must return DuplicateIgnored");
    PIG_CHECK(wal.balance() == 8000 && wal.lastSeqNo() == seqBeforeDup,
              "duplicate txId must not mutate balance or journal");

    // 同 matchId 二次锁单非法
    PIG_CHECK(wal.lockBet(wal.allocateTxId(), 101, BetChoice::Blue, 1000, 18) == TxStatus::InvalidStateTransition,
              "double lock on same matchId rejected");

    // Write-Ahead 故障注入：模拟 WriteFile/write 失败/部分写入与 Flush/fsync 失败
    const uint64_t sizeBeforeFault = std::filesystem::file_size(std::filesystem::u8path(wal.journalPath()));
    const std::vector<uint8_t> bytesBeforeFault = readFileRawBytes(wal.journalPath());
    const int64_t  balBeforeFault  = wal.balance();
    const uint64_t seqBeforeFault  = wal.lastSeqNo();

    for (JournalIoFaultMode fm : {JournalIoFaultMode::FailWriteZero,
                                  JournalIoFaultMode::FailWritePartial,
                                  JournalIoFaultMode::FailFlush}) {
        wal.setIoFaultModeForTest(fm);
        const uint64_t failTx = wal.allocateTxId();
        const TxStatus st = wal.settleBet(failTx, 101, 3600);
        PIG_CHECK(st == TxStatus::IoError, "injected I/O fault must return IoError");
        PIG_CHECK(!wal.isWritePoisoned(), "clean rollback must NOT poison handle");
        PIG_CHECK(!wal.lastIoError().empty(), "I/O fault must record diagnostic error");
        PIG_CHECK(wal.balance() == balBeforeFault, "I/O fault must not mutate in-memory balance");
        PIG_CHECK(wal.lastSeqNo() == seqBeforeFault, "I/O fault must not advance seqNo");
        PIG_CHECK(wal.findEscrow(101)->state == MatchEscrowState::Locked,
                  "I/O fault must not transition escrow state");
        const uint64_t curSize = std::filesystem::file_size(std::filesystem::u8path(wal.journalPath()));
        PIG_CHECK(curSize == sizeBeforeFault, "I/O fault must truncate file cleanly back to prevSize");
        PIG_CHECK(readFileRawBytes(wal.journalPath()) == bytesBeforeFault,
                  "I/O fault rollback must preserve exact prior ledger bytes");
    }
    wal.setIoFaultModeForTest(JournalIoFaultMode::None);

    // 正常结算：LOCKED -> SETTLED（终态）
    const uint64_t settleTx = wal.allocateTxId();
    PIG_CHECK(wal.settleBet(settleTx, 101, 3600) == TxStatus::Ok, "settleBet succeeds after fault cleared");
    PIG_CHECK(wal.balance() == 11600, "balance updated to 8000 + 3600 = 11600");

    // 终态禁止二次派彩/退款/重锁
    PIG_CHECK(wal.settleBet(settleTx, 101, 3600) == TxStatus::DuplicateIgnored, "same settle txId ignored");
    PIG_CHECK(wal.settleBet(wal.allocateTxId(), 101, 3600) == TxStatus::InvalidStateTransition,
              "SETTLED -> SETTLED forbidden");
    PIG_CHECK(wal.refundBet(wal.allocateTxId(), 101, RefundReason::ManualCancel) == TxStatus::InvalidStateTransition,
              "SETTLED -> REFUNDED forbidden");
    PIG_CHECK(wal.lockBet(wal.allocateTxId(), 101, BetChoice::Red, 500, 18) == TxStatus::InvalidStateTransition,
              "SETTLED -> LOCKED forbidden");
    PIG_CHECK(wal.balance() == 11600, "terminal rejection leaves balance unchanged");

    // 退款终态测试 + 破产救济豆规则（余额 <100 且无在途锁单，每日上限 3 次）
    PIG_CHECK(wal.lockBet(wal.allocateTxId(), 102, BetChoice::Blue, 11600, 18) == TxStatus::Ok,
              "all-in lock succeeds");
    PIG_CHECK(wal.balance() == 0, "balance is 0 while bet in flight");
    PIG_CHECK(!wal.canClaimRelief(20261204), "cannot claim relief while active escrow exists");
    PIG_CHECK(wal.claimRelief(wal.allocateTxId(), 20261204) == TxStatus::ReliefNotEligible,
              "relief rejected during active escrow");

    // 输掉该局（payout = 0）后可领每日 3 次救济豆
    PIG_CHECK(wal.settleBet(wal.allocateTxId(), 102, 0) == TxStatus::Ok, "loss settle succeeds");
    PIG_CHECK(wal.canClaimRelief(20261204), "eligible for relief when balance=0 and no escrow");

    for (int i = 1; i <= kMaxDailyRelief; ++i) {
        PIG_CHECK(wal.claimRelief(wal.allocateTxId(), 20261204) == TxStatus::Ok,
                  "relief #" + std::to_string(i) + " succeeds");
        PIG_CHECK(wal.balance() == kReliefGrant, "balance becomes 2000 after relief");
        PIG_CHECK(!wal.canClaimRelief(20261204), "not eligible when balance=2000 >= 100");
        // 全压输光以便测试下一次救济
        const uint64_t mid = 200 + static_cast<uint64_t>(i);
        PIG_CHECK(wal.lockBet(wal.allocateTxId(), mid, BetChoice::Red, kReliefGrant, 18) == TxStatus::Ok,
                  "bet all relief");
        PIG_CHECK(wal.settleBet(wal.allocateTxId(), mid, 0) == TxStatus::Ok, "lose relief");
    }

    // 第 4 次同日被拒绝，跨日重新允许
    PIG_CHECK(wal.dailyReliefUsed(20261204) == 3, "daily relief count is 3");
    PIG_CHECK(wal.claimRelief(wal.allocateTxId(), 20261204) == TxStatus::ReliefNotEligible,
              "4th relief on same day must be rejected");
    PIG_CHECK(wal.claimRelief(wal.allocateTxId(), 20261205) == TxStatus::Ok,
              "relief allowed on next day");
    PIG_CHECK(wal.balance() == kReliefGrant, "balance restored to 2000 on next day");

    // 重开持久化校验
    wal.close();
    const auto reopenRep = wal.open(dir);
    PIG_CHECK(reopenRep.status == JournalOpenStatus::Ok, "clean reopen Ok");
    PIG_CHECK(wal.balance() == kReliefGrant, "reopened balance preserved");
    PIG_CHECK(wal.dailyReliefUsed(20261204) == 3 && wal.dailyReliefUsed(20261205) == 1,
              "daily relief counters preserved across restart");

    wal.close();
    cleanupDir(dir);
}

void testWalletExclusivityRollbackPoisonAndRecoveryErrors() {
    // (a) 单写者独占锁：第二个并发打开者必须被拒绝且不得修改/截断账本；释放后重开成功
    {
        const std::string dir = makeTempDir("wallet_exclusivity");
        WalletJournal wal1;
        const auto rep1 = wal1.open(dir);
        PIG_CHECK(rep1.status == JournalOpenStatus::CreatedFresh, "first opener creates WAL cleanly");
        PIG_CHECK(wal1.lockBet(wal1.allocateTxId(), 701, BetChoice::Red, 1200, 18) == TxStatus::Ok,
                  "first opener locks bet cleanly");

        const uint64_t sizeBeforeSecond =
            std::filesystem::file_size(std::filesystem::u8path(wal1.journalPath()));
        const std::vector<uint8_t> bytesBeforeSecond = readFileRawBytes(wal1.journalPath());

        WalletJournal wal2;
        const auto rep2 = wal2.open(dir);
        PIG_CHECK(rep2.status == JournalOpenStatus::IoError,
                  "second concurrent opener must be rejected with IoError");
        PIG_CHECK(!wal2.isOpen(), "rejected second opener must not be open");
        PIG_CHECK(!rep2.errorMessage.empty(), "rejected second opener must report clear errorMessage");

        const uint64_t sizeAfterSecond =
            std::filesystem::file_size(std::filesystem::u8path(wal1.journalPath()));
        PIG_CHECK(sizeAfterSecond == sizeBeforeSecond,
                  "rejected second opener must not alter ledger size");
        PIG_CHECK(readFileRawBytes(wal1.journalPath()) == bytesBeforeSecond,
                  "rejected second opener must not alter ledger bytes");

        // 首个持有者关闭后，第二个打开者应可顺利打开并自动退还托管
        wal1.close();
        const auto rep2Retry = wal2.open(dir);
        PIG_CHECK(rep2Retry.status == JournalOpenStatus::Ok,
                  "second opener succeeds after first holder closes");
        PIG_CHECK(rep2Retry.autoRefundedCount == 1 && wal2.balance() == kDefaultBalance,
                  "reopened ledger recovers orphan locked bet cleanly");
        wal2.close();
        cleanupDir(dir);
    }

    // (b) 写入/落盘失败且回滚也失败：毒化句柄拒绝后续写入，并同时记录/报告两层故障
    {
        const std::string dir = makeTempDir("wallet_rollback_poison");
        WalletJournal wal;
        PIG_CHECK(wal.open(dir).status == JournalOpenStatus::CreatedFresh, "open WAL for rollback poison test");
        PIG_CHECK(wal.lockBet(wal.allocateTxId(), 801, BetChoice::Blue, 1500, 20) == TxStatus::Ok,
                  "initial lockBet before rollback failure");

        const uint64_t sizeBefore = std::filesystem::file_size(std::filesystem::u8path(wal.journalPath()));
        const int64_t  balBefore  = wal.balance();
        const uint64_t seqBefore  = wal.lastSeqNo();

        Logger::instance().clearRing();
        wal.setIoFaultModeForTest(JournalIoFaultMode::FailWritePartial);
        wal.setRollbackFaultForTest(true);

        const TxStatus failSt = wal.settleBet(wal.allocateTxId(), 801, 3000);
        PIG_CHECK(failSt == TxStatus::IoError, "write+rollback failure returns IoError");
        PIG_CHECK(wal.isWritePoisoned(), "rollback failure must poison WAL handle");
        PIG_CHECK(wal.balance() == balBefore && wal.lastSeqNo() == seqBefore,
                  "failed write+rollback must not mutate in-memory state");

        const std::string err = wal.lastIoError();
        const bool hasOrigLayer = (err.find("write(partial)") != std::string::npos ||
                                   err.find("write/flush failed") != std::string::npos);
        const bool hasRollbackLayer = (err.find("rollback failed") != std::string::npos);
        PIG_CHECK(hasOrigLayer && hasRollbackLayer,
                  "lastIoError must report BOTH original write/flush failure and rollback failure: " + err);

        bool loggedBothLayers = false;
        for (const auto& entry : Logger::instance().recentEntries()) {
            if (entry.find("write/flush failed") != std::string::npos &&
                entry.find("rollback failed") != std::string::npos) {
                loggedBothLayers = true;
                break;
            }
        }
        PIG_CHECK(loggedBothLayers, "Logger must record BOTH original write/flush failure and rollback failure");

        const uint64_t tornSize = std::filesystem::file_size(std::filesystem::u8path(wal.journalPath()));
        PIG_CHECK(tornSize == sizeBefore + kWalletFrameSize / 2,
                  "failed partial-write rollback leaves expected 32B torn tail untouched");

        // 清除故障注入后，同一已毒化句柄必须继续拒绝后续事务且不触碰账本
        wal.setIoFaultModeForTest(JournalIoFaultMode::None);
        wal.setRollbackFaultForTest(false);
        PIG_CHECK(wal.settleBet(wal.allocateTxId(), 801, 3000) == TxStatus::IoError,
                  "poisoned handle must reject subsequent settleBet");
        PIG_CHECK(wal.refundBet(wal.allocateTxId(), 801, RefundReason::ManualCancel) == TxStatus::IoError,
                  "poisoned handle must reject subsequent refundBet");
        PIG_CHECK(wal.lockBet(wal.allocateTxId(), 802, BetChoice::Red, 500, 18) == TxStatus::IoError,
                  "poisoned handle must reject subsequent lockBet");
        PIG_CHECK(!wal.canClaimRelief(20261206), "poisoned handle must disable relief claim");
        PIG_CHECK(std::filesystem::file_size(std::filesystem::u8path(wal.journalPath())) == tornSize,
                  "poisoned handle must never touch unknown-state ledger on subsequent calls");
        PIG_CHECK(wal.balance() == balBefore && wal.lastSeqNo() == seqBefore,
                  "poisoned handle rejections leave memory state unchanged");

        // 关闭并重新打开：走现有尾部损坏截断与孤儿锁单退款恢复
        wal.close();
        WalletJournal walRecovered;
        const auto recRep = walRecovered.open(dir);
        PIG_CHECK(recRep.status == JournalOpenStatus::RecoveredTailCorruption,
                  "reopen after rollback failure detects and recovers torn tail");
        PIG_CHECK(recRep.truncatedTailBytes == kWalletFrameSize / 2,
                  "reopen truncates exact 32B torn tail");
        PIG_CHECK(recRep.autoRefundedCount == 1 && walRecovered.balance() == kDefaultBalance,
                  "reopen auto-refunds locked bet and restores full balance");
        PIG_CHECK(!walRecovered.isWritePoisoned(), "freshly reopened handle is not poisoned");
        PIG_CHECK(walRecovered.lockBet(walRecovered.allocateTxId(), 803, BetChoice::Red, 500, 18) == TxStatus::Ok,
                  "freshly reopened handle accepts new transactions");
        walRecovered.close();
        cleanupDir(dir);
    }

    // (c) 恢复阶段 (open) 的截断与自动退款写入失败均须如实返回 IoError
    {
        const std::string dir = makeTempDir("wallet_recovery_io_errors");
        {
            WalletJournal wal;
            PIG_CHECK(wal.open(dir).status == JournalOpenStatus::CreatedFresh, "create WAL for recovery error test");
            PIG_CHECK(wal.lockBet(wal.allocateTxId(), 901, BetChoice::Red, 1000, 18) == TxStatus::Ok,
                      "write orphan lockBet for recovery error test");
            const std::string jpath = wal.journalPath();
            wal.close();
            // 追加 11 字节尾部半帧
            std::ofstream out(std::filesystem::u8path(jpath), std::ios::binary | std::ios::app);
            const char junk[11] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
            out.write(junk, sizeof(junk));
        }

        // 1) 恢复截断失败 -> IoError
        {
            WalletJournal walTruncFail;
            walTruncFail.setRollbackFaultForTest(true);
            const auto rep = walTruncFail.open(dir);
            PIG_CHECK(rep.status == JournalOpenStatus::IoError && !walTruncFail.isOpen(),
                      "truncate failure during open() recovery must report IoError");
            PIG_CHECK(!rep.errorMessage.empty(), "truncate failure during open() must include errorMessage");
            walTruncFail.setRollbackFaultForTest(false);
        }

        // 2) 截断成功但孤儿自动退款写盘失败 -> IoError
        {
            WalletJournal walRefundFail;
            walRefundFail.setIoFaultModeForTest(JournalIoFaultMode::FailWriteZero);
            const auto rep = walRefundFail.open(dir);
            PIG_CHECK(rep.status == JournalOpenStatus::IoError && !walRefundFail.isOpen(),
                      "auto-refund write failure during open() recovery must report IoError");
            PIG_CHECK(rep.errorMessage.find("Auto-refund failed") != std::string::npos,
                      "auto-refund failure errorMessage must explain recovery write failure");
            walRefundFail.setIoFaultModeForTest(JournalIoFaultMode::None);
        }

        // 3) 恢复故障解除后正常打开并自动退款成功
        {
            WalletJournal walOk;
            const auto rep = walOk.open(dir);
            PIG_CHECK(rep.status == JournalOpenStatus::Ok,
                      "subsequent clean open() succeeds after prior tail truncation");
            PIG_CHECK(rep.autoRefundedCount == 1 && walOk.balance() == kDefaultBalance,
                      "orphan bet auto-refunded cleanly once I/O recovers");
            walOk.close();
        }
        cleanupDir(dir);
    }

    std::cout << "WAL Contract | exclusivity lock + 3 fault rollbacks + rollback-poison + recovery I/O errors verified\n";
}

void testLegacyMigrationAndVersionedStats() {
    const std::string dir = makeTempDir("legacy_mig");
    const std::filesystem::path dirPath = std::filesystem::u8path(dir);

    // 构造旧版 pigcoins.dat (42888 币) 与旧版 stats.dat
    {
        std::ofstream f(dirPath / "pigcoins.dat", std::ios::binary);
        int32_t legacyBal = 42888;
        f.write(reinterpret_cast<const char*>(&legacyBal), sizeof(legacyBal));
    }
    {
        std::ofstream f(dirPath / "stats.dat", std::ios::binary);
        const char dummy[] = "LEGACY_V1_STATS_PAYLOAD";
        f.write(dummy, sizeof(dummy));
    }

    WalletJournal wal;
    const auto wrep = wal.open(dir);
    PIG_CHECK(wrep.status == JournalOpenStatus::MigratedLegacy, "legacy pigcoins.dat must trigger migration");
    PIG_CHECK(wrep.migratedLegacyCoins == 42888 && wal.balance() == 42888, "migrated balance equals 42888");
    PIG_CHECK(std::filesystem::exists(dirPath / "pigcoins.dat"), "legacy pigcoins.dat must not be deleted");
    PIG_CHECK(std::filesystem::exists(dirPath / "pigcoins.dat.bak"), "pigcoins.dat.bak backup created");
    wal.close();

    StatsStore store;
    const auto srep = store.load(dir);
    PIG_CHECK(srep.status == StatsLoadStatus::LegacyBackedUpFresh, "legacy stats.dat triggers isolated fresh v2 stats");
    PIG_CHECK(srep.legacyDetected && srep.legacyBackedUp, "legacy stats backup reported");
    PIG_CHECK(std::filesystem::exists(dirPath / "stats.dat"), "legacy stats.dat must NEVER be deleted");
    PIG_CHECK(std::filesystem::exists(dirPath / "stats_legacy.dat.bak"), "stats_legacy.dat.bak created");
    PIG_CHECK(store.data().totalMatches == 0, "v2 stats starts cleanly at 0");

    // 写入 1 场正常对局 + 1 场 AbortedByStepCap（必须忽略）
    MatchResult normalMr{};
    normalMr.mode        = MatchMode::TeamBattle;
    normalMr.termination = MatchTermination::Normal;
    normalMr.isDraw      = false;
    normalMr.winnerTeam  = TeamId::Red;
    PlayerMatchStats ps{};
    ps.id = 1; ps.character = CHAR_DAOYUAN; ps.team = TeamId::Red;
    ps.alive = true; ps.accumKills = 2; ps.accumDamage = 7; ps.accumCards = 15; ps.accumRounds = 6;
    normalMr.playerStats.push_back(ps);

    PIG_CHECK(store.recordMatch(normalMr), "normal TeamBattle recorded");
    MatchResult abortedMr = normalMr;
    abortedMr.termination = MatchTermination::AbortedByStepCap;
    PIG_CHECK(!store.recordMatch(abortedMr), "AbortedByStepCap must NOT be recorded in stats");
    PIG_CHECK(store.data().totalMatches == 1 && store.data().redWins == 1, "totalMatches remains 1");

    PIG_CHECK(store.save(dir), "save versioned stats succeeds");

    StatsStore store2;
    const auto srep2 = store2.load(dir);
    PIG_CHECK(srep2.status == StatsLoadStatus::Ok, "versioned stats reloads cleanly");
    PIG_CHECK(store2.data().totalMatches == 1 &&
              store2.data().chars[CHAR_DAOYUAN].wins == 1 &&
              store2.data().chars[CHAR_DAOYUAN].damage == 7,
              "reloaded stats fields match exactly");

    // 篡改 stats_r2_s2.dat 检验 CRC 损坏备份恢复
    {
        const std::filesystem::path v2Path = dirPath / StatsStore::versionedFileName();
        std::fstream f(v2Path, std::ios::binary | std::ios::in | std::ios::out);
        f.seekp(20);
        char b = 0x7F;
        f.write(&b, 1);
    }
    StatsStore store3;
    const auto srep3 = store3.load(dir);
    PIG_CHECK(srep3.status == StatsLoadStatus::CorruptBackedUpFresh, "corrupt v2 stats detected and backed up");
    PIG_CHECK(!srep3.backupPath.empty() && std::filesystem::exists(std::filesystem::u8path(srep3.backupPath)),
              "corrupt stats backup file created");

    cleanupDir(dir);
}

void testPerGamblerRngIsolationAndB15DrawAndStepCapAbort() {
    const std::array<PigCharacter, 5> red  = {CHAR_CUIPI, CHAR_TIANYU, CHAR_QIMO, CHAR_DAOYUAN, CHAR_YUQIU};
    const std::array<PigCharacter, 5> blue = {CHAR_QINGZHONG, CHAR_JIAHAO, CHAR_JIAXIN, CHAR_KUNKUN, CHAR_EE};

    // P0-2：赌徒个体 RNG 隔离验证
    BettingRound r1, r2;
    r1.startRound(red, blue, 777777ULL);
    r2.startRound(red, blue, 777777ULL);

    // 仅在 r2 污染 slot 3 的 gamblerRng，其余 11 路 gamblerRng 与 setupRng 必须不受影响
    for (int i = 0; i < 500; ++i) {
        (void)r2.mutableGamblerRngForTest(3)();
    }

    std::vector<DanmakuMsg> dm1, dm2;
    std::vector<BetRecord> b1, b2;
    r1.tick(50.0, dm1, b1);
    r2.tick(50.0, dm2, b2);

    PIG_CHECK(r1.isFinished() && r2.isFinished(), "both betting rounds finish at 50s");
    PIG_CHECK(r1.allBets().size() == kMaxGamblers && r2.allBets().size() == kMaxGamblers,
              "all 12 AI gamblers placed bets");

    for (size_t s = 0; s < kMaxGamblers; ++s) {
        if (s == 3) continue;
        // 若不是依赖前序票数的 Xiaozu，其独立 gamblerRng 状态必须 100% 比特一致
        const bool isXiaozu = (r1.schedule()[s].type == GamblerType::Xiaozu);
        if (!isXiaozu) {
            PIG_CHECK(serializeRngState(r1.gamblerRngForTest(s)) == serializeRngState(r2.gamblerRngForTest(s)),
                      "gamblerRng[" + std::to_string(s) + "] must be isolated from slot 3");
        }
    }

    // 相同种子完整复现性验证
    BettingRound r3;
    r3.startRound(red, blue, 777777ULL);
    std::vector<DanmakuMsg> dm3;
    std::vector<BetRecord> b3;
    r3.tick(50.0, dm3, b3);
    PIG_CHECK(r1.odds().redOddsTenths() == r3.odds().redOddsTenths() &&
              r1.odds().blueOddsTenths() == r3.odds().blueOddsTenths() &&
              r1.allBets().size() == r3.allBets().size(),
              "same masterSeed reproduces identical betting round");

    // B-15 修复验证：真平局 5.0x 派彩 + 步数熔断全额退款
    std::vector<BetRecord> sampleBets;
    {
        BetRecord br{}; br.gamblerId = 0; br.name = "玩家"; br.choice = BetChoice::Draw; br.amount = 1000; br.lockedOddsTenths = 50;
        sampleBets.push_back(br);
        BetRecord br2{}; br2.gamblerId = 1; br2.name = "路人1"; br2.choice = BetChoice::Red; br2.amount = 2000; br2.lockedOddsTenths = 18;
        sampleBets.push_back(br2);
    }

    MatchResult drawRes{};
    drawRes.termination = MatchTermination::RoundLimit;
    drawRes.isDraw      = true;
    drawRes.winnerTeam  = TeamId::None;
    const auto drawSettle = SettlementManager::settleBets(drawRes, sampleBets);
    PIG_CHECK(drawSettle[0].won && !drawSettle[0].refunded && drawSettle[0].payout == 5000,
              "B-15 fix: draw bet wins 5.0x payout on actual draw");
    PIG_CHECK(!drawSettle[1].won && drawSettle[1].payout == 0,
              "red bet loses on actual draw");

    MatchResult abortRes{};
    abortRes.termination = MatchTermination::AbortedByStepCap;
    abortRes.isDraw      = false;
    abortRes.winnerTeam  = TeamId::None;
    const auto abortSettle = SettlementManager::settleBets(abortRes, sampleBets);
    PIG_CHECK(abortSettle[0].refunded && !abortSettle[0].won && abortSettle[0].payout == 1000,
              "P0-5: AbortedByStepCap refunds draw bet full stake");
    PIG_CHECK(abortSettle[1].refunded && !abortSettle[1].won && abortSettle[1].payout == 2000,
              "P0-5: AbortedByStepCap refunds red bet full stake");

    // 端到端 TeamBattleSession 步数熔断作废测试
    const std::string dir = makeTempDir("stepcap_abort");
    WalletJournal wal;
    StatsStore stats;
    PIG_CHECK(wal.open(dir).status == JournalOpenStatus::CreatedFresh, "open wal for stepcap test");
    stats.load(dir);

    TeamBattleSession sess;
    sess.prepareMatch(555, 123456ULL, AIPolicyKind::Heuristic);
    const auto betOut = sess.placePlayerBet(wal, BetChoice::Red, 1500);
    PIG_CHECK(betOut.status == TxStatus::Ok && wal.balance() == 8500, "player bet locked");

    // 重复下注与提前封盘后下注均必须被拒绝
    const auto dupBet = sess.placePlayerBet(wal, BetChoice::Blue, 500);
    PIG_CHECK(dupBet.status == TxStatus::InvalidStateTransition && wal.balance() == 8500,
              "duplicate player bet rejected cleanly");
    sess.finishBettingEarly();

    // 人工构造步数熔断终局，验证自动退款且不入统计
    sess.mutableEngineForTest().mutableStateForTest().termination = MatchTermination::AbortedByStepCap;
    sess.mutableEngineForTest().mutableStateForTest().result.termination = MatchTermination::AbortedByStepCap;
    sess.mutableEngineForTest().mutableStateForTest().result.mode = MatchMode::TeamBattle;

    const auto fin = sess.finalizeMatch(wal, stats, dir);
    PIG_CHECK(fin.abortedByStepCap && fin.playerRefunded && !fin.statsRecorded,
              "step-cap finalize auto-refunds and skips stats");
    PIG_CHECK(wal.balance() == 10000, "full 1500 stake refunded to 10000");
    PIG_CHECK(stats.data().totalMatches == 0, "aborted match excluded from stats");

    // 幂等二次 finalize
    const auto fin2 = sess.finalizeMatch(wal, stats, dir);
    PIG_CHECK(fin2.alreadyFinalized && wal.balance() == 10000, "second finalize is idempotent");

    wal.close();
    cleanupDir(dir);
}

void testCommentarySafetyAndRngIsolation() {
    // B-11 修复验证：全事件类型 & 全 12 角色在 ASan/Debug 下安全值语义生成
    BattleCommentary comm;
    std::mt19937_64 rng(999ULL);

    const std::array<EventType, 16> types = {
        EventType::Draw, EventType::PlayKill, EventType::Dodge, EventType::Duel,
        EventType::Heal, EventType::Equip, EventType::AreaSpell, EventType::Damage,
        EventType::LoseHp, EventType::Die, EventType::Dismantle, EventType::Steal,
        EventType::Garden, EventType::DelayedPlace, EventType::Wuxie, EventType::SkillTrigger
    };

    for (int ch = 0; ch < CHAR_COUNT; ++ch) {
        for (EventType et : types) {
            GameEvent ev{};
            ev.type     = et;
            ev.cardId   = static_cast<CardId>((ch * 7 + static_cast<int>(et)) % DECK_SIZE);
            ev.amount   = 2;
            ev.skillTag = "测试技能";
            ev.text     = "技能生效";
            const std::string line = comm.generate(ev, static_cast<PigCharacter>(ch),
                                                   charName(static_cast<PigCharacter>(ch)),
                                                   "脆皮猪", rng);
            PIG_CHECK(!line.empty(), "commentary output must be non-empty safe string");
        }
    }

    // P0-1：commentaryRng 不影响比赛逻辑结果与 finalStateHash
    TeamBattleSession s1, s2;
    s1.prepareMatch(1, 202699ULL, AIPolicyKind::Heuristic);
    s2.prepareMatch(1, 202699ULL, AIPolicyKind::Heuristic);
    s1.finishBettingEarly();
    s2.finishBettingEarly();

    while (!s1.engine().isGameOver()) {
        s1.stepBattle();
    }
    while (!s2.engine().isGameOver()) {
        // s2 直接驱动底层 engine_.step()，完全不消费 commentaryRng
        s2.mutableEngineForTest().step();
    }
    PIG_CHECK(s1.engine().result().finalStateHash == s2.engine().result().finalStateHash &&
              s1.engine().result().winnerTeam == s2.engine().result().winnerTeam &&
              s1.engine().result().roundsPlayed == s2.engine().result().roundsPlayed,
              "commentaryRng must have zero impact on match outcome and finalStateHash");
}

} // namespace

int main() {
    Logger::instance().setLevel(LogLevel::Error);
    pig_test::LeakGuard leakGuard;

    testJournalFrameCodecAndCrc();
    testOddsAndIntegerPayoutMath();
    testWalletFsmIdempotencyReliefAndFaultRollback();
    testWalletExclusivityRollbackPoisonAndRecoveryErrors();
    testLegacyMigrationAndVersionedStats();
    testPerGamblerRngIsolationAndB15DrawAndStepCapAbort();
    testCommentarySafetyAndRngIsolation();

    Logger::instance().clearRing();
    Logger::instance().configureFile("");

    const bool leakFree = leakGuard.verifyZeroLeaks();
    if (pig_test::failureCount() > 0 || !leakFree) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " economy check(s) failed.\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount() << " economy & WAL checks passed (0 leaks)\n";
    return 0;
}
