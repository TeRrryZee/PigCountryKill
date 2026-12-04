#include "team/wallet_journal.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "core/logger.h"
#include "core/versions.h"

namespace pig {

namespace {

inline void writeLe16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
}

inline void writeLe32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

inline void writeLe64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFULL);
    }
}

inline uint16_t readLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t readLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline uint64_t readLe64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= (static_cast<uint64_t>(p[i]) << (i * 8));
    }
    return v;
}

#ifdef _WIN32
std::wstring utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring w(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), &w[0], needed);
    return w;
}

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string s(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], needed, nullptr, nullptr);
    return s;
}
#endif

std::string makeTimestampTag() {
    auto now = std::chrono::system_clock::now();
    auto secs = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    return std::to_string(secs);
}

} // namespace

uint32_t computeCrc32(const uint8_t* data, size_t len) {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        initialized = true;
    }

    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFU] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFU;
}

void encodeJournalFrame(const JournalRecord& rec, std::array<uint8_t, kWalletFrameSize>& out) {
    out.fill(0);
    writeLe32(out.data() + 0,  rec.magic);
    writeLe16(out.data() + 4,  rec.walletSchemaVer);
    writeLe16(out.data() + 6,  static_cast<uint16_t>(rec.recordType));
    writeLe64(out.data() + 8,  rec.seqNo);
    writeLe64(out.data() + 16, rec.txId);
    writeLe64(out.data() + 24, rec.matchId);
    writeLe64(out.data() + 32, static_cast<uint64_t>(rec.amount));
    writeLe32(out.data() + 40, rec.auxA);
    writeLe32(out.data() + 44, rec.auxB);
    // [48..59] 保留零字节（已 fill(0)）
    const uint32_t crc = computeCrc32(out.data(), 60);
    writeLe32(out.data() + 60, crc);
}

bool decodeJournalFrame(const std::array<uint8_t, kWalletFrameSize>& in,
                        JournalRecord& out,
                        uint32_t* outComputedCrc) {
    const uint32_t computed = computeCrc32(in.data(), 60);
    if (outComputedCrc) *outComputedCrc = computed;
    const uint32_t storedCrc = readLe32(in.data() + 60);

    out.magic           = readLe32(in.data() + 0);
    out.walletSchemaVer = readLe16(in.data() + 4);
    out.recordType      = static_cast<WalletTxType>(readLe16(in.data() + 6));
    out.seqNo           = readLe64(in.data() + 8);
    out.txId            = readLe64(in.data() + 16);
    out.matchId         = readLe64(in.data() + 24);
    out.amount          = static_cast<int64_t>(readLe64(in.data() + 32));
    out.auxA            = readLe32(in.data() + 40);
    out.auxB            = readLe32(in.data() + 44);
    out.crc32           = storedCrc;

    if (out.magic != kWalletJournalMagic) return false;
    if (out.walletSchemaVer != static_cast<uint16_t>(WALLET_SCHEMA_VERSION)) return false;
    if (storedCrc != computed) return false;

    // 校验保留字节全 0
    for (size_t i = 48; i < 60; ++i) {
        if (in[i] != 0) return false;
    }

    const uint16_t rt = static_cast<uint16_t>(out.recordType);
    if (rt < static_cast<uint16_t>(WalletTxType::InitGrant) ||
        rt > static_cast<uint16_t>(WalletTxType::ReliefGrant)) {
        return false;
    }
    return true;
}

uint32_t currentLocalDateYyyymmdd() {
#ifdef _WIN32
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return static_cast<uint32_t>(st.wYear) * 10000U +
           static_cast<uint32_t>(st.wMonth) * 100U +
           static_cast<uint32_t>(st.wDay);
#else
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
    localtime_r(&now, &tmBuf);
    return static_cast<uint32_t>(tmBuf.tm_year + 1900) * 10000U +
           static_cast<uint32_t>(tmBuf.tm_mon + 1) * 100U +
           static_cast<uint32_t>(tmBuf.tm_mday);
#endif
}

std::string WalletJournal::defaultDataDir() {
#ifdef _WIN32
    wchar_t exePath[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        std::filesystem::path p(exePath);
        return wideToUtf8(p.parent_path().wstring());
    }
#endif
    return ".";
}

WalletJournal::WalletJournal() = default;

WalletJournal::~WalletJournal() {
    close();
}

void WalletJournal::close() {
    closeNativeHandle();
    isOpen_        = false;
    corruptLocked_ = false;
    balance_       = 0;
    nextSeqNo_     = 1;
    maxSeenTxId_   = 0;
    committedTxIds_.clear();
    escrows_.clear();
    dailyRelief_.clear();
    history_.clear();
}

bool WalletJournal::openNativeHandle(const std::string& path, bool createIfMissing, std::string* err) {
    closeNativeHandle();
#ifdef _WIN32
    const std::wstring wpath = utf8ToWide(path);
    const DWORD disp = createIfMissing ? OPEN_ALWAYS : OPEN_EXISTING;
    HANDLE h = CreateFileW(
        wpath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        disp,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        if (err) *err = "CreateFileW failed, winerr=" + std::to_string(GetLastError());
        return false;
    }
    nativeHandle_ = static_cast<void*>(h);
    return true;
#else
    (void)path;
    (void)createIfMissing;
    if (err) *err = "Non-Windows WAL handle not supported";
    return false;
#endif
}

void WalletJournal::closeNativeHandle() {
#ifdef _WIN32
    if (nativeHandle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(nativeHandle_));
        nativeHandle_ = nullptr;
    }
#endif
}

bool WalletJournal::getFileSize(uint64_t& outSize) const {
    outSize = 0;
#ifdef _WIN32
    if (!nativeHandle_) return false;
    LARGE_INTEGER li{};
    if (!GetFileSizeEx(static_cast<HANDLE>(nativeHandle_), &li)) return false;
    outSize = static_cast<uint64_t>(li.QuadPart);
    return true;
#else
    return false;
#endif
}

bool WalletJournal::truncateTo(uint64_t newSize) const {
#ifdef _WIN32
    if (!nativeHandle_) return false;
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(newSize);
    if (!SetFilePointerEx(static_cast<HANDLE>(nativeHandle_), li, nullptr, FILE_BEGIN)) {
        return false;
    }
    if (!SetEndOfFile(static_cast<HANDLE>(nativeHandle_))) {
        return false;
    }
    FlushFileBuffers(static_cast<HANDLE>(nativeHandle_));
    return true;
#else
    (void)newSize;
    return false;
#endif
}

bool WalletJournal::readAllBytes(std::vector<uint8_t>& outBytes) const {
    outBytes.clear();
#ifdef _WIN32
    if (!nativeHandle_) return false;
    uint64_t sz = 0;
    if (!getFileSize(sz)) return false;
    if (sz == 0) return true;
    LARGE_INTEGER zero{};
    if (!SetFilePointerEx(static_cast<HANDLE>(nativeHandle_), zero, nullptr, FILE_BEGIN)) {
        return false;
    }
    outBytes.resize(static_cast<size_t>(sz));
    size_t offset = 0;
    while (offset < outBytes.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(outBytes.size() - offset, 1U << 20));
        DWORD readNow = 0;
        if (!ReadFile(static_cast<HANDLE>(nativeHandle_), outBytes.data() + offset, chunk, &readNow, nullptr)) {
            return false;
        }
        if (readNow == 0) break;
        offset += static_cast<size_t>(readNow);
    }
    outBytes.resize(offset);
    return true;
#else
    return false;
#endif
}

bool WalletJournal::writeExactAndFlush(const uint8_t* data, size_t len, uint32_t* outWinErr) {
    if (outWinErr) *outWinErr = 0;
#ifdef _WIN32
    if (!nativeHandle_) return false;
    HANDLE h = static_cast<HANDLE>(nativeHandle_);

    uint64_t prevSize = 0;
    if (!getFileSize(prevSize)) {
        if (outWinErr) *outWinErr = GetLastError();
        return false;
    }

    LARGE_INTEGER endPos{};
    endPos.QuadPart = static_cast<LONGLONG>(prevSize);
    if (!SetFilePointerEx(h, endPos, nullptr, FILE_BEGIN)) {
        if (outWinErr) *outWinErr = GetLastError();
        return false;
    }

    // 故障注入：模拟 WriteFile 返回 0 或仅写入半帧后失败
    if (ioFaultMode_ == JournalIoFaultMode::FailWriteZero) {
        if (outWinErr) *outWinErr = ERROR_WRITE_FAULT;
        truncateTo(prevSize);
        return false;
    }
    if (ioFaultMode_ == JournalIoFaultMode::FailWritePartial) {
        const size_t half = std::max<size_t>(1, len / 2);
        DWORD written = 0;
        WriteFile(h, data, static_cast<DWORD>(half), &written, nullptr);
        if (outWinErr) *outWinErr = ERROR_DISK_FULL;
        truncateTo(prevSize);
        return false;
    }

    size_t writtenTotal = 0;
    while (writtenTotal < len) {
        DWORD writtenNow = 0;
        const DWORD toWrite = static_cast<DWORD>(len - writtenTotal);
        if (!WriteFile(h, data + writtenTotal, toWrite, &writtenNow, nullptr) || writtenNow == 0) {
            if (outWinErr) *outWinErr = GetLastError();
            truncateTo(prevSize);
            return false;
        }
        writtenTotal += static_cast<size_t>(writtenNow);
    }

    if (ioFaultMode_ == JournalIoFaultMode::FailFlush) {
        if (outWinErr) *outWinErr = ERROR_IO_DEVICE;
        truncateTo(prevSize);
        return false;
    }

    if (!FlushFileBuffers(h)) {
        if (outWinErr) *outWinErr = GetLastError();
        truncateTo(prevSize);
        return false;
    }
    return true;
#else
    (void)data;
    (void)len;
    return false;
#endif
}

bool WalletJournal::validateRecordTransition(const WalletJournal& self, const JournalRecord& rec) {
    if (rec.seqNo != self.nextSeqNo_) return false;
    if (rec.txId == 0 || self.committedTxIds_.count(rec.txId) != 0) return false;
    if (rec.amount < 0) return false;

    switch (rec.recordType) {
        case WalletTxType::InitGrant:
        case WalletTxType::LegacyMigrate:
            return self.history_.empty() && rec.amount <= kMaxBalance;

        case WalletTxType::BetLock: {
            if (rec.matchId == 0) return false;
            if (rec.amount < kMinStake || rec.amount > self.balance_) return false;
            const auto it = self.escrows_.find(rec.matchId);
            if (it != self.escrows_.end() && it->second.state != MatchEscrowState::None) {
                return false;
            }
            const auto ch = static_cast<BetChoice>(rec.auxB & 0xFFU);
            if (ch != BetChoice::Red && ch != BetChoice::Blue && ch != BetChoice::Draw) {
                return false;
            }
            const int32_t oddsT = static_cast<int32_t>(rec.auxA);
            if (oddsT < kMinOddsTenths || oddsT > kDrawOddsTenths) return false;
            return true;
        }

        case WalletTxType::BetSettle: {
            const auto it = self.escrows_.find(rec.matchId);
            if (it == self.escrows_.end() || it->second.state != MatchEscrowState::Locked) {
                return false;
            }
            if (rec.amount > kMaxPayoutCap) return false;
            if (self.balance_ > kMaxBalance - rec.amount) return false;
            return true;
        }

        case WalletTxType::BetRefund: {
            const auto it = self.escrows_.find(rec.matchId);
            if (it == self.escrows_.end() || it->second.state != MatchEscrowState::Locked) {
                return false;
            }
            if (rec.amount != it->second.stake) return false;
            if (self.balance_ > kMaxBalance - rec.amount) return false;
            return true;
        }

        case WalletTxType::ReliefGrant: {
            if (rec.amount != kReliefGrant) return false;
            if (rec.auxA == 0) return false;
            if (self.balance_ >= kReliefThreshold) return false;
            if (self.activeEscrowCount() > 0) return false;
            if (self.dailyReliefUsed(rec.auxA) >= kMaxDailyRelief) return false;
            if (self.balance_ > kMaxBalance - rec.amount) return false;
            return true;
        }
    }
    return false;
}

void WalletJournal::applyValidatedRecordInMemory(const JournalRecord& rec) {
    committedTxIds_.insert(rec.txId);
    if (rec.txId > maxSeenTxId_) maxSeenTxId_ = rec.txId;
    nextSeqNo_ = rec.seqNo + 1;

    switch (rec.recordType) {
        case WalletTxType::InitGrant:
        case WalletTxType::LegacyMigrate:
            balance_ = rec.amount;
            break;

        case WalletTxType::BetLock: {
            balance_ -= rec.amount;
            MatchEscrow e{};
            e.matchId    = rec.matchId;
            e.state      = MatchEscrowState::Locked;
            e.choice     = static_cast<BetChoice>(rec.auxB & 0xFFU);
            e.stake      = rec.amount;
            e.oddsTenths = static_cast<int32_t>(rec.auxA);
            e.lockTxId   = rec.txId;
            escrows_[rec.matchId] = e;
            break;
        }

        case WalletTxType::BetSettle: {
            auto& e = escrows_[rec.matchId];
            e.state         = MatchEscrowState::Settled;
            e.settledPayout = rec.amount;
            balance_ += rec.amount;
            break;
        }

        case WalletTxType::BetRefund: {
            auto& e = escrows_[rec.matchId];
            e.state         = MatchEscrowState::Refunded;
            e.settledPayout = rec.amount;
            balance_ += rec.amount;
            break;
        }

        case WalletTxType::ReliefGrant: {
            balance_ += rec.amount;
            dailyRelief_[rec.auxA] += 1;
            break;
        }
    }

    history_.push_back(rec);
}

TxStatus WalletJournal::appendRecordWriteAhead(JournalRecord rec) {
    if (corruptLocked_) return TxStatus::CorruptJournal;
    if (!isOpen_) return TxStatus::JournalNotOpen;

    rec.magic           = kWalletJournalMagic;
    rec.walletSchemaVer = static_cast<uint16_t>(WALLET_SCHEMA_VERSION);
    rec.seqNo           = nextSeqNo_;

    std::array<uint8_t, kWalletFrameSize> frame{};
    encodeJournalFrame(rec, frame);
    rec.crc32 = readLe32(frame.data() + 60);

    uint32_t winErr = 0;
    if (!writeExactAndFlush(frame.data(), frame.size(), &winErr)) {
        Logger::instance().log(LogLevel::Error, "WAL",
                               "appendRecordWriteAhead failed, rolled back file; winErr=" +
                               std::to_string(winErr));
        return TxStatus::IoError;
    }

    // 仅在磁盘写入并 FlushFileBuffers 成功后提交内存状态
    applyValidatedRecordInMemory(rec);
    return TxStatus::Ok;
}

JournalOpenReport WalletJournal::open(const std::string& dataDir) {
    close();
    JournalOpenReport report{};
    dataDir_ = dataDir.empty() ? defaultDataDir() : dataDir;

    std::error_code ec;
    const std::filesystem::path dirPath = std::filesystem::u8path(dataDir_);
    std::filesystem::create_directories(dirPath, ec);
    if (ec) {
        report.status = JournalOpenStatus::IoError;
        report.errorMessage = "create_directories failed: " + ec.message();
        return report;
    }

    const std::filesystem::path jnlPath = dirPath / "wallet_journal_v1.jnl";
    const std::filesystem::path legacyCoinsPath = dirPath / "pigcoins.dat";
    const std::filesystem::path legacyBackupPath = dirPath / "pigcoins.dat.bak";
    journalPath_ = jnlPath.u8string();

    const bool journalExisted = std::filesystem::exists(jnlPath, ec) &&
                                std::filesystem::file_size(jnlPath, ec) > 0;

    std::string openErr;
    if (!openNativeHandle(journalPath_, true, &openErr)) {
        report.status = JournalOpenStatus::IoError;
        report.errorMessage = openErr;
        return report;
    }

    if (!journalExisted) {
        isOpen_ = true;
        // 检查旧版 pigcoins.dat 并执行无损备份 + 迁移
        if (std::filesystem::exists(legacyCoinsPath, ec)) {
            if (!std::filesystem::exists(legacyBackupPath, ec)) {
                std::filesystem::copy_file(legacyCoinsPath, legacyBackupPath, ec);
            }
            int64_t legacyBalance = kDefaultBalance;
            std::ifstream in(legacyCoinsPath, std::ios::binary);
            int32_t rawBal = 0;
            if (in.read(reinterpret_cast<char*>(&rawBal), sizeof(rawBal)) && rawBal >= 0) {
                legacyBalance = std::min<int64_t>(rawBal, kMaxBalance);
            }

            JournalRecord rec{};
            rec.recordType = WalletTxType::LegacyMigrate;
            rec.txId       = allocateTxId();
            rec.matchId    = 0;
            rec.amount     = legacyBalance;
            if (appendRecordWriteAhead(rec) != TxStatus::Ok) {
                close();
                report.status = JournalOpenStatus::IoError;
                report.errorMessage = "failed to write LegacyMigrate record";
                return report;
            }
            report.status = JournalOpenStatus::MigratedLegacy;
            report.validFramesLoaded = 1;
            report.migratedLegacyCoins = legacyBalance;
            return report;
        }

        // 全新账本：写入 10,000 初始猪猪币
        JournalRecord rec{};
        rec.recordType = WalletTxType::InitGrant;
        rec.txId       = allocateTxId();
        rec.matchId    = 0;
        rec.amount     = kDefaultBalance;
        if (appendRecordWriteAhead(rec) != TxStatus::Ok) {
            close();
            report.status = JournalOpenStatus::IoError;
            report.errorMessage = "failed to write InitGrant record";
            return report;
        }
        report.status = JournalOpenStatus::CreatedFresh;
        report.validFramesLoaded = 1;
        return report;
    }

    // 已有账本：逐帧校验与重放
    std::vector<uint8_t> bytes;
    if (!readAllBytes(bytes)) {
        close();
        report.status = JournalOpenStatus::IoError;
        report.errorMessage = "readAllBytes failed";
        return report;
    }

    const size_t fullFrameCount = bytes.size() / kWalletFrameSize;
    const size_t remainderBytes = bytes.size() % kWalletFrameSize;

    size_t validFrameCount = 0;
    bool hitMiddleCorrupt  = false;
    bool hitTailCorrupt    = false;

    for (size_t i = 0; i < fullFrameCount; ++i) {
        std::array<uint8_t, kWalletFrameSize> frame{};
        std::memcpy(frame.data(), bytes.data() + i * kWalletFrameSize, kWalletFrameSize);

        JournalRecord rec{};
        const bool decoded = decodeJournalFrame(frame, rec);
        const bool validSeqAndFsm = decoded && validateRecordTransition(*this, rec);

        if (validSeqAndFsm) {
            applyValidatedRecordInMemory(rec);
            ++validFrameCount;
            continue;
        }

        // 区分“仅末帧损坏”与“中间帧损坏”
        const bool isLastFrame = (i + 1 == fullFrameCount) && (remainderBytes == 0);
        if (isLastFrame) {
            hitTailCorrupt = true;
            break;
        } else {
            hitMiddleCorrupt = true;
            break;
        }
    }

    if (hitMiddleCorrupt) {
        closeNativeHandle();
        const std::filesystem::path bakPath =
            dirPath / ("wallet_journal_corrupt_" + makeTimestampTag() + ".jnl.bak");
        std::filesystem::copy_file(jnlPath, bakPath, std::filesystem::copy_options::overwrite_existing, ec);

        corruptLocked_ = true;
        isOpen_        = false;
        report.status = JournalOpenStatus::CorruptMiddleFrame;
        report.validFramesLoaded = validFrameCount;
        report.corruptBackupPath = bakPath.u8string();
        report.errorMessage = "Middle WAL frame CRC/sequence corruption detected; preserved backup without overwriting";
        Logger::instance().log(LogLevel::Error, "WAL", report.errorMessage + " -> " + report.corruptBackupPath);
        return report;
    }

    const uint64_t validByteEnd = static_cast<uint64_t>(validFrameCount) * kWalletFrameSize;
    if (hitTailCorrupt || remainderBytes > 0) {
        report.truncatedTailBytes = static_cast<uint64_t>(bytes.size()) - validByteEnd;
        if (!truncateTo(validByteEnd)) {
            close();
            report.status = JournalOpenStatus::IoError;
            report.errorMessage = "Failed to truncate corrupt WAL tail";
            return report;
        }
        Logger::instance().log(LogLevel::Warn, "WAL",
                               "Truncated corrupt/partial WAL tail bytes=" +
                               std::to_string(report.truncatedTailBytes));
        report.status = JournalOpenStatus::RecoveredTailCorruption;
    } else {
        report.status = JournalOpenStatus::Ok;
    }

    isOpen_ = true;
    report.validFramesLoaded = validFrameCount;

    // 若截断后文件变为空（如首帧就半写崩溃），补写初始资金避免无头账本
    if (validFrameCount == 0) {
        JournalRecord rec{};
        rec.recordType = WalletTxType::InitGrant;
        rec.txId       = allocateTxId();
        rec.amount     = kDefaultBalance;
        if (appendRecordWriteAhead(rec) != TxStatus::Ok) {
            close();
            report.status = JournalOpenStatus::IoError;
            report.errorMessage = "Failed to initialize empty recovered WAL";
            return report;
        }
    }

    // 崩溃恢复：自动为所有残留 LOCKED 托管追加 TX_BET_REFUND（按 matchId 升序保证确定性）
    std::vector<uint64_t> orphanMatches;
    for (const auto& kv : escrows_) {
        if (kv.second.state == MatchEscrowState::Locked) {
            orphanMatches.push_back(kv.first);
        }
    }
    std::sort(orphanMatches.begin(), orphanMatches.end());
    for (uint64_t mid : orphanMatches) {
        const TxStatus st = refundBet(allocateTxId(), mid, RefundReason::CrashOrphanUnlock);
        if (st == TxStatus::Ok) {
            report.autoRefundedCount += 1;
            Logger::instance().log(LogLevel::Warn, "WAL",
                                   "Auto-refunded orphan locked bet for matchId=" + std::to_string(mid));
        }
    }

    return report;
}

uint64_t WalletJournal::allocateTxId() {
    ++maxSeenTxId_;
    return maxSeenTxId_;
}

size_t WalletJournal::activeEscrowCount() const {
    size_t count = 0;
    for (const auto& kv : escrows_) {
        if (kv.second.state == MatchEscrowState::Locked) ++count;
    }
    return count;
}

int32_t WalletJournal::dailyReliefUsed(uint32_t dateYyyymmdd) const {
    const auto it = dailyRelief_.find(dateYyyymmdd);
    return (it != dailyRelief_.end()) ? it->second : 0;
}

bool WalletJournal::canClaimRelief(uint32_t dateYyyymmdd) const {
    if (!isOpen_ || corruptLocked_) return false;
    const uint32_t day = (dateYyyymmdd == 0) ? currentLocalDateYyyymmdd() : dateYyyymmdd;
    if (balance_ >= kReliefThreshold) return false;
    if (activeEscrowCount() > 0) return false;
    if (dailyReliefUsed(day) >= kMaxDailyRelief) return false;
    if (balance_ > kMaxBalance - kReliefGrant) return false;
    return true;
}

const MatchEscrow* WalletJournal::findEscrow(uint64_t matchId) const {
    const auto it = escrows_.find(matchId);
    return (it != escrows_.end()) ? &it->second : nullptr;
}

TxStatus WalletJournal::lockBet(uint64_t txId, uint64_t matchId, BetChoice choice,
                                int64_t stake, int32_t oddsTenths) {
    if (corruptLocked_) return TxStatus::CorruptJournal;
    if (!isOpen_) return TxStatus::JournalNotOpen;
    if (txId == 0 || matchId == 0) return TxStatus::InvalidAmount;
    if (committedTxIds_.count(txId) != 0) return TxStatus::DuplicateIgnored;

    // 严格状态机：仅允许 NONE -> LOCKED
    const auto it = escrows_.find(matchId);
    if (it != escrows_.end() && it->second.state != MatchEscrowState::None) {
        return TxStatus::InvalidStateTransition;
    }

    if (choice != BetChoice::Red && choice != BetChoice::Blue && choice != BetChoice::Draw) {
        return TxStatus::InvalidAmount;
    }
    if (oddsTenths < kMinOddsTenths || oddsTenths > kDrawOddsTenths) {
        return TxStatus::InvalidAmount;
    }
    if (stake < kMinStake) return TxStatus::InvalidAmount;
    if (stake > balance_) return TxStatus::InsufficientBalance;

    const int64_t maxStake = OddsCalculator::maxAllowedStake(balance_, oddsTenths);
    if (maxStake <= 0 || stake > maxStake) return TxStatus::ExceedsLimit;

    JournalRecord rec{};
    rec.recordType = WalletTxType::BetLock;
    rec.txId       = txId;
    rec.matchId    = matchId;
    rec.amount     = stake;
    rec.auxA       = static_cast<uint32_t>(oddsTenths);
    rec.auxB       = static_cast<uint32_t>(choice);
    return appendRecordWriteAhead(rec);
}

TxStatus WalletJournal::settleBet(uint64_t txId, uint64_t matchId, int64_t payout,
                                  uint32_t outcomeFlags) {
    if (corruptLocked_) return TxStatus::CorruptJournal;
    if (!isOpen_) return TxStatus::JournalNotOpen;
    if (txId == 0 || matchId == 0) return TxStatus::InvalidAmount;
    if (committedTxIds_.count(txId) != 0) return TxStatus::DuplicateIgnored;

    // 严格状态机：仅允许 LOCKED -> SETTLED，终态禁止任何二次转换
    const auto it = escrows_.find(matchId);
    if (it == escrows_.end() || it->second.state != MatchEscrowState::Locked) {
        return TxStatus::InvalidStateTransition;
    }

    if (payout < 0 || payout > kMaxPayoutCap) return TxStatus::ExceedsLimit;
    if (balance_ > kMaxBalance - payout) return TxStatus::ExceedsLimit;

    JournalRecord rec{};
    rec.recordType = WalletTxType::BetSettle;
    rec.txId       = txId;
    rec.matchId    = matchId;
    rec.amount     = payout;
    rec.auxA       = static_cast<uint32_t>(it->second.oddsTenths);
    rec.auxB       = outcomeFlags;
    return appendRecordWriteAhead(rec);
}

TxStatus WalletJournal::refundBet(uint64_t txId, uint64_t matchId, RefundReason reason) {
    if (corruptLocked_) return TxStatus::CorruptJournal;
    if (!isOpen_) return TxStatus::JournalNotOpen;
    if (txId == 0 || matchId == 0) return TxStatus::InvalidAmount;
    if (committedTxIds_.count(txId) != 0) return TxStatus::DuplicateIgnored;

    // 严格状态机：仅允许 LOCKED -> REFUNDED，终态禁止任何二次转换
    const auto it = escrows_.find(matchId);
    if (it == escrows_.end() || it->second.state != MatchEscrowState::Locked) {
        return TxStatus::InvalidStateTransition;
    }

    const int64_t refundAmt = it->second.stake;
    if (balance_ > kMaxBalance - refundAmt) return TxStatus::ExceedsLimit;

    JournalRecord rec{};
    rec.recordType = WalletTxType::BetRefund;
    rec.txId       = txId;
    rec.matchId    = matchId;
    rec.amount     = refundAmt;
    rec.auxA       = static_cast<uint32_t>(it->second.oddsTenths);
    rec.auxB       = static_cast<uint32_t>(reason);
    return appendRecordWriteAhead(rec);
}

TxStatus WalletJournal::claimRelief(uint64_t txId, uint32_t dateYyyymmdd) {
    if (corruptLocked_) return TxStatus::CorruptJournal;
    if (!isOpen_) return TxStatus::JournalNotOpen;
    if (txId == 0) return TxStatus::InvalidAmount;
    if (committedTxIds_.count(txId) != 0) return TxStatus::DuplicateIgnored;

    const uint32_t day = (dateYyyymmdd == 0) ? currentLocalDateYyyymmdd() : dateYyyymmdd;
    if (!canClaimRelief(day)) return TxStatus::ReliefNotEligible;

    JournalRecord rec{};
    rec.recordType = WalletTxType::ReliefGrant;
    rec.txId       = txId;
    rec.matchId    = 0;
    rec.amount     = kReliefGrant;
    rec.auxA       = day;
    rec.auxB       = static_cast<uint32_t>(dailyReliefUsed(day) + 1);
    return appendRecordWriteAhead(rec);
}

} // namespace pig
