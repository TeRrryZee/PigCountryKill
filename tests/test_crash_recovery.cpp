#include <array>
#include <chrono>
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
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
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
#else
std::string getSelfExecutablePath() {
#ifdef __APPLE__
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size == 0) return {};
    std::vector<char> buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
    return std::string(buf.data());
#else
    std::vector<char> buf(4096, '\0');
    for (;;) {
        const ssize_t n = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
        if (n < 0) return {};
        if (static_cast<size_t>(n) < buf.size() - 1) {
            buf[static_cast<size_t>(n)] = '\0';
            return std::string(buf.data());
        }
        buf.resize(buf.size() * 2, '\0');
    }
#endif
}
#endif

int runChildStage(const std::string& stage,
                  const std::string& dir,
                  const std::string& eventName,
                  int readyFd) {
    WalletJournal wal;
    const auto rep = wal.open(dir);
    if (rep.status != JournalOpenStatus::CreatedFresh && rep.status != JournalOpenStatus::Ok) {
        return 2;
    }

    if (stage == "A") {
        // Stage A: 下注锁单并 Flush/fsync 后被强杀（尚未结算）
        if (wal.lockBet(1001, 501, BetChoice::Red, 2500, 18) != TxStatus::Ok) return 3;
    } else if (stage == "B") {
        // Stage B: 锁单并派彩结算 Flush/fsync 后被强杀
        if (wal.lockBet(2001, 502, BetChoice::Blue, 1000, 18) != TxStatus::Ok) return 3;
        if (wal.settleBet(2002, 502, 1800) != TxStatus::Ok) return 4;
    } else if (stage == "C") {
        // Stage C: 输光并领取 1 次救济豆 Flush/fsync 后被强杀
        if (wal.lockBet(3001, 503, BetChoice::Red, 10000, 18) != TxStatus::Ok) return 3;
        if (wal.settleBet(3002, 503, 0) != TxStatus::Ok) return 4;
        if (wal.claimRelief(3003, 20261204) != TxStatus::Ok) return 5;
    } else if (stage == "D_PARTIAL") {
        // Stage D1: 锁单后模拟尾部 27 字节半截写崩溃
        if (wal.lockBet(4001, 504, BetChoice::Red, 2000, 18) != TxStatus::Ok) return 3;
        const std::string jpath = wal.journalPath();
        wal.close();
        {
            std::ofstream out(std::filesystem::u8path(jpath), std::ios::binary | std::ios::app);
            const char torn[27] = {'J', 'G', 'I', 'P', 1, 0, 4, 0, 9, 9, 9, 9, 9, 9, 9, 9,
                                   1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
            out.write(torn, sizeof(torn));
            out.flush();
            if (!out.good()) return 6;
        }
    } else if (stage == "D_BADLAST") {
        // Stage D2: 锁单后追加 1 个 CRC 损坏的完整 64B 末帧并强杀
        if (wal.lockBet(4101, 505, BetChoice::Blue, 1500, 22) != TxStatus::Ok) return 3;
        const std::string jpath = wal.journalPath();
        wal.close();
        {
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
            if (!out.good()) return 6;
        }
    } else if (stage == "E_MIDDLE") {
        // Stage E: 写满 4 帧，破坏中间第 2 帧 CRC 后强杀
        if (wal.lockBet(5001, 506, BetChoice::Red, 1000, 18) != TxStatus::Ok) return 3;
        if (wal.settleBet(5002, 506, 1800) != TxStatus::Ok) return 4;
        if (wal.lockBet(5003, 507, BetChoice::Blue, 500, 20) != TxStatus::Ok) return 5;
        const std::string jpath = wal.journalPath();
        wal.close();
        {
            std::fstream io(std::filesystem::u8path(jpath), std::ios::binary | std::ios::in | std::ios::out);
            io.seekg(static_cast<std::streamoff>(kWalletFrameSize + 20));
            char b = 0;
            io.read(&b, 1);
            b = static_cast<char>(static_cast<uint8_t>(b) ^ 0x5AU);
            io.seekp(static_cast<std::streamoff>(kWalletFrameSize + 20));
            io.write(&b, 1);
            io.flush();
            if (!io.good()) return 6;
        }
    } else {
        return 9;
    }

    // 通知父进程落盘就绪，随后等待被操作系统强杀（A/B/C 刻意不调用 wal.close()）
#ifdef _WIN32
    (void)readyFd;
    HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, utf8ToWideTest(eventName).c_str());
    if (ev) {
        SetEvent(ev);
        CloseHandle(ev);
    }
    Sleep(60000);
    return 0;
#else
    (void)eventName;
    if (readyFd < 0) return 10;
    const char readyByte = 'R';
    ssize_t written = 0;
    do {
        written = ::write(readyFd, &readyByte, 1);
    } while (written < 0 && errno == EINTR);
    ::close(readyFd);
    if (written != 1) return 11;
    for (;;) {
        ::pause();
    }
#endif
}

bool spawnAndTerminateChild(const std::string& stage, const std::string& dir) {
#ifdef _WIN32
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
        // 真正执行操作系统级强杀，模拟进程崩溃瞬停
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
#else
    const std::string exePath = getSelfExecutablePath();
    if (exePath.empty()) return false;

    int pipeFds[2] = {-1, -1};
    if (::pipe(pipeFds) != 0) return false;

    // 读端仅父进程使用，设置 CLOEXEC；写端显式允许子进程 execv 继承
    (void)::fcntl(pipeFds[0], F_SETFD, FD_CLOEXEC);
    (void)::fcntl(pipeFds[1], F_SETFD, 0);

    std::vector<std::string> argStorage = {
        exePath,
        "--child-stage",
        stage,
        "--dir",
        dir,
        "--ready-fd",
        std::to_string(pipeFds[1])
    };
    std::vector<char*> argvPtrs;
    argvPtrs.reserve(argStorage.size() + 1);
    for (auto& s : argStorage) {
        argvPtrs.push_back(&s[0]);
    }
    argvPtrs.push_back(nullptr);

    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipeFds[0]);
        ::close(pipeFds[1]);
        return false;
    }
    if (pid == 0) {
        ::close(pipeFds[0]);
        ::execv(exePath.c_str(), argvPtrs.data());
        ::_exit(127);
    }

    // 父进程关闭写端，带 10 秒超时等待子进程落盘就绪字节
    ::close(pipeFds[1]);

    bool gotReady = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (;;) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) break;
        const int remainMs = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        struct pollfd pfd{};
        pfd.fd     = pipeFds[0];
        pfd.events = POLLIN;
        const int prc = ::poll(&pfd, 1, std::max(1, remainMs));
        if (prc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (prc == 0) {
            break; // 超时
        }
        if (pfd.revents & (POLLIN | POLLHUP | POLLERR)) {
            char readyByte = 0;
            ssize_t n = 0;
            do {
                n = ::read(pipeFds[0], &readyByte, 1);
            } while (n < 0 && errno == EINTR);
            gotReady = (n == 1 && readyByte == 'R');
            break;
        }
    }
    ::close(pipeFds[0]);

    int status = 0;
    auto reapChild = [pid, &status]() -> pid_t {
        pid_t w = -1;
        do {
            w = ::waitpid(pid, &status, 0);
        } while (w < 0 && errno == EINTR);
        return w;
    };

    if (!gotReady) {
        (void)::kill(pid, SIGKILL);
        (void)reapChild();
        return false;
    }

    // 真正发送 SIGKILL 强杀子进程并回收，显式断言 WIFSIGNALED && WTERMSIG == SIGKILL
    const int killRc = ::kill(pid, SIGKILL);
    const pid_t waited = reapChild();
    const bool killedBySigkill = (killRc == 0) &&
                                 (waited == pid) &&
                                 WIFSIGNALED(status) &&
                                 (WTERMSIG(status) == SIGKILL);
    PIG_CHECK(killedBySigkill, "Stage " + stage + " child must terminate with WIFSIGNALED && WTERMSIG==SIGKILL");
    return killedBySigkill;
#endif
}

std::string freshDir(const std::string& name) {
    static uint64_t seq = 0;
    ++seq;
#ifdef _WIN32
    const uint64_t pid = static_cast<uint64_t>(GetCurrentProcessId());
#else
    const uint64_t pid = static_cast<uint64_t>(::getpid());
#endif
    const std::filesystem::path p =
        std::filesystem::temp_directory_path() /
        ("pig_v2_crash_" + std::to_string(pid) + "_" + std::to_string(seq) + "_" + name);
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

} // namespace

int main(int argc, char** argv) {
    std::string stage;
    std::string dir;
    std::string eventName;
    int readyFd = -1;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--child-stage" && i + 1 < argc) stage = argv[++i];
        else if (arg == "--dir" && i + 1 < argc) dir = argv[++i];
        else if (arg == "--ready-event" && i + 1 < argc) eventName = argv[++i];
        else if (arg == "--ready-fd" && i + 1 < argc) readyFd = std::stoi(argv[++i]);
    }
    if (!stage.empty()) {
        Logger::instance().setLevel(LogLevel::Error);
        return runChildStage(stage, dir, eventName, readyFd);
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
#ifdef _WIN32
    std::cout << "PASS: " << pig_test::checkCount()
              << " TerminateProcess WAL crash-recovery checks passed (0 leaks)\n";
#else
    std::cout << "PASS: " << pig_test::checkCount()
              << " SIGKILL WAL crash-recovery checks passed (0 leaks)\n";
#endif
    return 0;
}
