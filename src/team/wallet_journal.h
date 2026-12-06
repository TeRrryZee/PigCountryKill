#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "team/betting_system.h"

namespace pig {

constexpr uint32_t kWalletJournalMagic = 0x5049474AU; // "PIGJ" 小端 uint32
constexpr size_t   kWalletFrameSize    = 64;

enum class WalletTxType : uint16_t {
    InitGrant     = 1,
    LegacyMigrate = 2,
    BetLock       = 3,
    BetSettle     = 4,
    BetRefund     = 5,
    ReliefGrant   = 6
};

enum class RefundReason : uint32_t {
    None              = 0,
    CrashOrphanUnlock = 1,
    AbortedByStepCap  = 2,
    ModeSwitchOrReset = 3,
    ManualCancel      = 4
};

enum class MatchEscrowState : uint8_t {
    None     = 0,
    Locked   = 1,
    Settled  = 2,
    Refunded = 3
};

enum class TxStatus : uint8_t {
    Ok = 0,
    DuplicateIgnored,
    InvalidStateTransition,
    InsufficientBalance,
    InvalidAmount,
    ExceedsLimit,
    ReliefNotEligible,
    JournalNotOpen,
    CorruptJournal,
    IoError
};

enum class JournalOpenStatus : uint8_t {
    Ok = 0,
    CreatedFresh,
    MigratedLegacy,
    RecoveredTailCorruption,
    CorruptMiddleFrame,
    IoError
};

enum class JournalIoFaultMode : uint8_t {
    None = 0,
    FailWritePartial,
    FailWriteZero,
    FailFlush
};

struct JournalRecord {
    uint32_t     magic           = kWalletJournalMagic;
    uint16_t     walletSchemaVer = 1;
    WalletTxType recordType      = WalletTxType::InitGrant;
    uint64_t     seqNo           = 0;
    uint64_t     txId            = 0;
    uint64_t     matchId         = 0;
    int64_t      amount          = 0;
    uint32_t     auxA            = 0; // oddsTenths 或 YYYYMMDD
    uint32_t     auxB            = 0; // BetChoice / outcomeFlags / RefundReason
    uint32_t     crc32           = 0; // 覆盖精确字节 [0..59]
};

struct MatchEscrow {
    uint64_t         matchId    = 0;
    MatchEscrowState state      = MatchEscrowState::None;
    BetChoice        choice     = BetChoice::None;
    int64_t          stake      = 0;
    int32_t          oddsTenths = 0;
    uint64_t         lockTxId   = 0;
    int64_t          settledPayout = 0;
};

struct JournalOpenReport {
    JournalOpenStatus status             = JournalOpenStatus::IoError;
    uint64_t          validFramesLoaded  = 0;
    uint64_t          truncatedTailBytes = 0;
    uint64_t          autoRefundedCount  = 0;
    int64_t           migratedLegacyCoins = -1;
    std::string       corruptBackupPath;
    std::string       errorMessage;
};

// IEEE 802.3 CRC32（供 WAL 账本与版本化统计文件共用）
uint32_t computeCrc32(const uint8_t* data, size_t len);

// 显式小端 64B 定长帧编解码（禁止结构体 memcpy）
void encodeJournalFrame(const JournalRecord& rec, std::array<uint8_t, kWalletFrameSize>& out);
bool decodeJournalFrame(const std::array<uint8_t, kWalletFrameSize>& in,
                        JournalRecord& out,
                        uint32_t* outComputedCrc = nullptr);

// 获取当前本地日期 YYYYMMDD（用于破产救济豆每日次数限制）
uint32_t currentLocalDateYyyymmdd();

class WalletJournal {
public:
    WalletJournal();
    ~WalletJournal();

    WalletJournal(const WalletJournal&) = delete;
    WalletJournal& operator=(const WalletJournal&) = delete;

    // 打开或初始化 dataDir/wallet_journal_v1.jnl
    // - 自动处理旧版 pigcoins.dat 备份(pigcoins.dat.bak)与迁移
    // - 仅尾部半写/末帧 CRC 错：截断恢复 + 自动退还残留 LOCKED 托管
    // - 中间帧损坏：备份 wallet_journal_corrupt_<ts>.jnl.bak 并返回 CorruptMiddleFrame 拒绝静默覆盖
    JournalOpenReport open(const std::string& dataDir);
    void close();

    bool isOpen() const { return isOpen_; }
    bool isCorruptLocked() const { return corruptLocked_; }
    bool isWritePoisoned() const { return writePoisoned_; }
    const std::string& journalPath() const { return journalPath_; }
    const std::string& lastIoError() const { return lastIoError_; }

    // 事务操作（全部严格先落盘 + FlushFileBuffers，成功后才提交内存状态）
    TxStatus lockBet(uint64_t txId, uint64_t matchId, BetChoice choice,
                     int64_t stake, int32_t oddsTenths);

    TxStatus settleBet(uint64_t txId, uint64_t matchId, int64_t payout,
                       uint32_t outcomeFlags = 0);

    TxStatus refundBet(uint64_t txId, uint64_t matchId, RefundReason reason);

    TxStatus claimRelief(uint64_t txId, uint32_t dateYyyymmdd = 0);

    // 辅助：生成单调唯一 txId（重启后仍严格高于历史所有 txId）
    uint64_t allocateTxId();

    // 只读状态查询
    int64_t  balance() const { return balance_; }
    uint64_t lastSeqNo() const { return nextSeqNo_ > 0 ? nextSeqNo_ - 1 : 0; }
    size_t   activeEscrowCount() const;
    int32_t  dailyReliefUsed(uint32_t dateYyyymmdd) const;
    bool     canClaimRelief(uint32_t dateYyyymmdd = 0) const;
    const MatchEscrow* findEscrow(uint64_t matchId) const;
    const std::vector<JournalRecord>& history() const { return history_; }

    // 故障注入接口（仅用于测试写入/落盘与回滚失败路径）
    void setIoFaultModeForTest(JournalIoFaultMode mode) { ioFaultMode_ = mode; }
    void setRollbackFaultForTest(bool failRollback) { rollbackFaultForTest_ = failRollback; }

    static std::string defaultDataDir();

private:
    bool openNativeHandle(const std::string& path, bool createIfMissing, std::string* err);
    void closeNativeHandle();
    bool getFileSize(uint64_t& outSize) const;
    bool truncateTo(uint64_t newSize, uint32_t* outSysErr = nullptr) const;
    bool readAllBytes(std::vector<uint8_t>& outBytes) const;
    bool writeExactAndFlush(const uint8_t* data, size_t len, uint32_t* outSysErr);
    void handleWriteFailureRollback(uint64_t prevSize, const char* origStage, uint32_t origErr);

    TxStatus appendRecordWriteAhead(JournalRecord rec);
    void applyValidatedRecordInMemory(const JournalRecord& rec);
    static bool validateRecordTransition(const WalletJournal& self, const JournalRecord& rec);

    std::string dataDir_;
    std::string journalPath_;
#ifdef _WIN32
    void*       nativeHandle_ = nullptr; // Win32 HANDLE (INVALID_HANDLE_VALUE -> nullptr)
#else
    int         nativeFd_     = -1;      // POSIX fd (flock LOCK_EX held for lifetime)
#endif
    bool        isOpen_        = false;
    bool        corruptLocked_ = false;
    bool        writePoisoned_ = false;
    std::string lastIoError_;

    int64_t  balance_      = 0;
    uint64_t nextSeqNo_    = 1;
    uint64_t maxSeenTxId_  = 0;

    std::unordered_set<uint64_t>              committedTxIds_;
    std::unordered_map<uint64_t, MatchEscrow> escrows_;
    std::unordered_map<uint32_t, int32_t>     dailyRelief_;
    std::vector<JournalRecord>                history_;

    JournalIoFaultMode ioFaultMode_          = JournalIoFaultMode::None;
    bool               rollbackFaultForTest_ = false;
};

} // namespace pig
