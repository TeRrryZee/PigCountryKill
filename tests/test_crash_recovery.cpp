#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "core/logger.h"
#include "team/wallet_journal.h"
#include "tests/test_harness.h"

namespace {

using namespace pig;

#ifdef _WIN32
std::wstring utf8ToWideTest(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

int runChildStage(const std::string& stage, const std::string& dir, const std::string& eventName) {
    WalletJournal wal;
    const auto rep = wal.open(dir);
    if (rep.status != JournalOpenStatus::CreatedFresh && rep.status != JournalOpenStatus::Ok) {
        return 2;
    }

    if (stage == "A") {
        // Stage A: 下注锁单并 Flush 后被强杀（尚未结算）
        if (wal.lockBet(1001, 501, BetChoice::Red, 2500, 18) != TxStatus::Ok) return 3;
    } else if (stage == "B") {
        // Stage B: 锁单并派彩结算 Flush 后被强杀
        if (wal.lockBet(2001, 502, BetChoice::Blue, 1000, 18) != TxStatus::Ok) return 3;
        if (wal.settleBet(2002, 502, 1800) != TxStatus::Ok) return 4;
    } else if (stage == "C") {
        // Stage C: 输光并领取 1 次救济豆 Flush 后被强杀
        if (wal.lockBet(3001, 503, BetChoice::Red, 10000, 18) != TxStatus::Ok) return 3;
        if (wal.settleBet(3002, 503, 0) != TxStatus::Ok) return 4;
        if (wal.claimRelief(3003, 20261204) != TxStatus::Ok) return 5;
    } else if (stage == "D_PARTIAL") {
        // Stage D1: 锁单后模拟尾部 27 字节半截写崩溃
        if (wal.lockBet(4001, 504, BetChoice::Red, 2000, 18) != TxStatus::Ok) return 3;
        const std::string jpath = wal.journalPath();
        wal.close();
        std::ofstream out(std::filesystem::u8path(jpath), std::ios::binary | std::ios::app);
        const char torn[27] = {'J', 'G', 'I', 'P', 1, 0, 4, 0, 9, 9, 9, 9, 9, 9, 9, 9, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
        out.write(torn, sizeof(torn));
        out.flush();
    } else if (stage == "D_BADLAST") {
        // Stage D2: 锁单后追加 1 个 CRC 损坏的完整 64B 末帧并强杀
        if (wal.lockBet(4101, 505, BetChoice::Blue, 1500, 22) != TxStatus::Ok) return 3;
        const std::string jpath = wal.journalPath();
        wal.close();
        JournalRecord bogus{};
        bogus.recordType = WalletTxType::BetSettle;
        bogus.seqNo      = 3;
        bogus.txId       = 4102;
        bogus.matchId    = 505;
        bogus.amount     = 3300;
        std::array<uint8_t, kWalletFrameSize> frame{};
        encodeJournalFrame(bogus, frame);
        frame[63] ^= 0xFFU; // 破坏末帧 CRC
        std::ofstream out(std::filesystem::u8path(jpath), std::ios::binary | std::ios::app);
        out.write(reinterpret_cast<const char*>(frame.data()), static_cast<std::streamsize>(frame.size()));
        out.flush();
    } else if (stage == "E_MIDDLE") {
        // Stage E: 写满 4 帧，破坏中间第 2 帧 CRC 后强杀
        if (wal.lockBet(5001, 506, BetChoice::Red, 1000, 18) != TxStatus::Ok) return 3;
        if (wal.settleBet(5002, 506, 1800) != TxStatus::Ok) return 4;
        if (wal.lockBet(5003, 507, BetChoice::Blue, 500, 20) != TxStatus::Ok) return 5;
        const std::string jpath = wal.journalPath();
        wal.close();
        std::fstream io(std::filesystem::u8path(jpath), std::ios::binary | std::ios::in | std::ios::out);
        io.seekg(static_cast<std::streamoff>(kWalletFrameSize + 20));
        char b = 0;
        io.read(&b, 1);
        b = static_cast<char>(static_cast<uint8_t>(b) ^ 0x5AU);
        io.seekp(static_cast<std::streamoff>(kWalletFrameSize + 20));
        io.write(&b, 1);
        io.flush();
    } else {
        return 9;
    }

    // 通知父进程落盘就绪，随后等待被 TerminateProcess 强杀（刻意不调用 close）
    HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, utf8ToWideTest(eventName).c_str());
    if (ev) {
        SetEvent(ev);
        CloseHandle(ev);
    }
    Sleep(60000);
    return 0;
}

bool spawnAndTerminateChild(const std::string& stage, const std::string& dir) {
    wchar_t exeBuf[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;

    const std::string eventName = "Local\\PigWalCrashReady_" + stage + "_" + std::to_string(GetCurrentProcessId());
    HANDLE hEvent = CreateEventW(nullptr, TRUE, FALSE, utf8ToWideTest(eventName).c_str());
    if (!hEvent) return false;

    const std::wstring cmdLine =
        L"\"" + std::wstring(exeBuf) + L"\" --child-stage " + utf8ToWideTest(stage) +
        L" --dir \"" + utf8ToWideTest(dir) + L"\" --ready-event " + utf8ToWideTest(eventName);

    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};

    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(hEvent);
        return false;
    }

    // 等待子进程完成 WAL Flush 并发出信号（最多 10 秒）
    const DWORD waitRes = WaitForSingleObject(hEvent, 10000);
    bool ok = false;
    if (waitRes == WAIT_OBJECT_0) {
        // 真正执行操作系统级强杀，模拟进程崩溃/断电瞬停
        ok = (TerminateProcess(pi.hProcess, 137) != 0);
        WaitForSingleObject(pi.hProcess, 5000);
    } else {
        TerminateProcess(pi.hProcess, 138);
        WaitForSingleObject(pi.hProcess, 5000);
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hEvent);
    return ok;
}

std::string freshDir(const std::string& name) {
    const std::filesystem::path p = std::filesystem::temp_directory_path() / ("pig_v2_crash_" + name);
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p.u8string();
}

void removeDir(const std::string& dir) {
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::u8path(dir), ec);
}

void runAllCrashRecoveryScenarios() {
    // 场景 A：锁单后、结算前进程强杀 -> 重启自动退款，不吞币，禁止二次结算
    {
        const std::string dir = freshDir("stage_A");
        PIG_CHECK(spawnAndTerminateChild("A", dir), "Stage A child terminated cleanly");

        WalletJournal wal;
        const auto rep = wal.open(dir);
        PIG_CHECK(rep.status == JournalOpenStatus::Ok, "Stage A journal opens cleanly");
        PIG_CHECK(rep.autoRefundedCount == 1, "Stage A auto-refunded 1 orphan locked bet");
        PIG_CHECK(wal.balance() == 10000, "Stage A restored full 10000 coins without coin loss");
        PIG_CHECK(wal.findEscrow(501) && wal.findEscrow(501)->state == MatchEscrowState::Refunded,
                  "Stage A match 501 transitioned to REFUNDED");
        PIG_CHECK(wal.settleBet(wal.allocateTxId(), 501, 4500) == TxStatus::InvalidStateTransition,
                  "Stage A late settle on refunded match forbidden");
        PIG_CHECK(wal.refundBet(wal.allocateTxId(), 501, RefundReason::CrashOrphanUnlock) == TxStatus::InvalidStateTransition,
                  "Stage A duplicate refund forbidden");
        wal.close();
        removeDir(dir);
    }

    // 场景 B：派彩落盘后进程强杀 -> 重启保留派彩，不重复派彩、不误退款
    {
        const std::string dir = freshDir("stage_B");
        PIG_CHECK(spawnAndTerminateChild("B", dir), "Stage B child terminated cleanly");

        WalletJournal wal;
        const auto rep = wal.open(dir);
        PIG_CHECK(rep.status == JournalOpenStatus::Ok, "Stage B journal opens cleanly");
        PIG_CHECK(rep.autoRefundedCount == 0, "Stage B must NOT refund already-settled bet");
        PIG_CHECK(wal.balance() == 10800, "Stage B retained exact settled balance 10800");
        PIG_CHECK(wal.settleBet(2002, 502, 1800) == TxStatus::DuplicateIgnored,
                  "Stage B replay of settle txId ignored");
        PIG_CHECK(wal.settleBet(wal.allocateTxId(), 502, 1800) == TxStatus::InvalidStateTransition,
                  "Stage B second settle with new txId forbidden");
        PIG_CHECK(wal.balance() == 10800, "Stage B balance strictly 10800");
        wal.close();
        removeDir(dir);
    }

    // 场景 C：救济豆落盘后强杀 -> 重启保持余额与当日领取计数，防刷每日 3 次上限
    {
        const std::string dir = freshDir("stage_C");
        PIG_CHECK(spawnAndTerminateChild("C", dir), "Stage C child terminated cleanly");

        WalletJournal wal;
        const auto rep = wal.open(dir);
        PIG_CHECK(rep.status == JournalOpenStatus::Ok, "Stage C journal opens cleanly");
        PIG_CHECK(wal.balance() == 2000, "Stage C preserved 2000 relief balance");
        PIG_CHECK(wal.dailyReliefUsed(20261204) == 1, "Stage C preserved daily relief count 1/3");
        PIG_CHECK(wal.claimRelief(3003, 20261204) == TxStatus::DuplicateIgnored,
                  "Stage C replay of relief txId ignored");
        wal.close();
        removeDir(dir);
    }

    // 场景 D1 & D2：尾部 27 字节半截写 / 末帧 CRC 损坏强杀 -> 截断尾坏 + 自动退还托管本金
    {
        const std::string dir1 = freshDir("stage_D1");
        PIG_CHECK(spawnAndTerminateChild("D_PARTIAL", dir1), "Stage D1 child terminated cleanly");
        WalletJournal wal1;
        const auto rep1 = wal1.open(dir1);
        PIG_CHECK(rep1.status == JournalOpenStatus::RecoveredTailCorruption, "Stage D1 detected torn tail");
        PIG_CHECK(rep1.truncatedTailBytes == 27, "Stage D1 truncated exact 27 torn tail bytes");
        PIG_CHECK(rep1.autoRefundedCount == 1 && wal1.balance() == 10000,
                  "Stage D1 auto-refunded locked bet and restored 10000 coins");
        PIG_CHECK(wal1.lockBet(wal1.allocateTxId(), 599, BetChoice::Red, 500, 18) == TxStatus::Ok,
                  "Stage D1 journal remains fully writable after tail recovery");
        wal1.close();
        removeDir(dir1);

        const std::string dir2 = freshDir("stage_D2");
        PIG_CHECK(spawnAndTerminateChild("D_BADLAST", dir2), "Stage D2 child terminated cleanly");
        WalletJournal wal2;
        const auto rep2 = wal2.open(dir2);
        PIG_CHECK(rep2.status == JournalOpenStatus::RecoveredTailCorruption, "Stage D2 detected corrupt last frame");
        PIG_CHECK(rep2.truncatedTailBytes == kWalletFrameSize, "Stage D2 truncated exact 64B corrupt last frame");
        PIG_CHECK(rep2.autoRefundedCount == 1 && wal2.balance() == 10000,
                  "Stage D2 auto-refunded locked bet and restored 10000 coins");
        wal2.close();
        removeDir(dir2);
    }

    // 场景 E：中间帧 CRC 损坏 -> 拒绝静默覆盖、保留只读备份并返回 CorruptMiddleFrame
    {
        const std::string dir = freshDir("stage_E");
        PIG_CHECK(spawnAndTerminateChild("E_MIDDLE", dir), "Stage E child terminated cleanly");

        const uint64_t origSize =
            std::filesystem::file_size(std::filesystem::u8path(dir) / "wallet_journal_v1.jnl");

        WalletJournal wal;
        const auto rep = wal.open(dir);
        PIG_CHECK(rep.status == JournalOpenStatus::CorruptMiddleFrame,
                  "Stage E must report CorruptMiddleFrame");
        PIG_CHECK(wal.isCorruptLocked() && !wal.isOpen(),
                  "Stage E locks journal to block silent overwrite");
        PIG_CHECK(!rep.corruptBackupPath.empty() &&
                  std::filesystem::exists(std::filesystem::u8path(rep.corruptBackupPath)),
                  "Stage E created wallet_journal_corrupt_*.jnl.bak");
        PIG_CHECK(wal.lockBet(wal.allocateTxId(), 999, BetChoice::Red, 100, 18) == TxStatus::CorruptJournal,
                  "Stage E rejects writes while corrupt-locked");
        const uint64_t afterSize =
            std::filesystem::file_size(std::filesystem::u8path(dir) / "wallet_journal_v1.jnl");
        PIG_CHECK(afterSize == origSize, "Stage E did not silently truncate or zero original file");
        wal.close();
        removeDir(dir);
    }
}
#endif

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    std::string stage;
    std::string dir;
    std::string eventName;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--child-stage" && i + 1 < argc) stage = argv[++i];
        else if (arg == "--dir" && i + 1 < argc) dir = argv[++i];
        else if (arg == "--ready-event" && i + 1 < argc) eventName = argv[++i];
    }
    if (!stage.empty()) {
        Logger::instance().setLevel(LogLevel::Error);
        return runChildStage(stage, dir, eventName);
    }

    Logger::instance().setLevel(LogLevel::Error);
    pig_test::LeakGuard leakGuard;

    runAllCrashRecoveryScenarios();

    Logger::instance().clearRing();
    Logger::instance().configureFile("");

    const bool leakFree = leakGuard.verifyZeroLeaks();
    if (pig_test::failureCount() > 0 || !leakFree) {
        std::cerr << "FAILED: " << pig_test::failureCount() << " crash recovery check(s) failed.\n";
        return 1;
    }
    std::cout << "PASS: " << pig_test::checkCount()
              << " TerminateProcess WAL crash-recovery checks passed (0 leaks)\n";
    return 0;
#else
    (void)argc;
    (void)argv;
    std::cout << "SKIP: Win32 TerminateProcess crash recovery requires Windows\n";
    return 0;
#endif
}
