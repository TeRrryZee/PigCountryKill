#include "team/settlement.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#endif

#include "core/logger.h"
#include "core/rng.h"
#include "core/versions.h"
#include "team/wallet_journal.h"

namespace pig {

namespace {

constexpr uint32_t kStatsMagic = 0x50494753U; // "PIGS"

inline void appendLe32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFU));
}

inline void appendLe64(std::vector<uint8_t>& buf, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFULL));
    }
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
std::wstring utf8ToWideStats(const std::string& utf8) {
    if (utf8.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring w(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), &w[0], needed);
    return w;
}
#endif

std::string timestampSuffix() {
    auto now = std::chrono::system_clock::now();
    return std::to_string(std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count());
}

} // namespace

void TeamStatsData::clear() {
    redWins      = 0;
    blueWins     = 0;
    draws        = 0;
    totalMatches = 0;
    for (auto& e : chars) {
        e = CharStatEntry{};
    }
}

bool TeamStatsData::isSane() const {
    if (redWins < 0 || blueWins < 0 || draws < 0 || totalMatches < 0) return false;
    if (redWins + blueWins + draws != totalMatches) return false;
    for (const auto& e : chars) {
        if (e.wins < 0 || e.games < 0 || e.survivals < 0 ||
            e.kills < 0 || e.damage < 0 || e.rounds < 0 || e.cards < 0) {
            return false;
        }
        if (e.wins > e.games || e.survivals > e.games) return false;
    }
    return true;
}

std::string StatsStore::versionedFileName() {
    return "stats_r" + std::to_string(RULESET_VERSION) +
           "_s" + std::to_string(STATS_SCHEMA_VERSION) + ".dat";
}

StatsLoadReport StatsStore::load(const std::string& dataDir) {
    StatsLoadReport report{};
    data_.clear();

    const std::string dir = dataDir.empty() ? WalletJournal::defaultDataDir() : dataDir;
    std::error_code ec;
    const std::filesystem::path dirPath = std::filesystem::u8path(dir);
    std::filesystem::create_directories(dirPath, ec);

    // 历史 stats.dat 永不删除，首次发现即只读备份为 stats_legacy.dat.bak
    const std::filesystem::path legacyPath = dirPath / "stats.dat";
    const std::filesystem::path legacyBak  = dirPath / "stats_legacy.dat.bak";
    if (std::filesystem::exists(legacyPath, ec)) {
        report.legacyDetected = true;
        if (!std::filesystem::exists(legacyBak, ec)) {
            std::filesystem::copy_file(legacyPath, legacyBak, ec);
            if (!ec) {
                report.legacyBackedUp = true;
                report.backupPath = legacyBak.u8string();
            }
        } else {
            report.legacyBackedUp = true;
            report.backupPath = legacyBak.u8string();
        }
    }

    const std::filesystem::path filePath = dirPath / versionedFileName();
    report.statsFilePath = filePath.u8string();

    if (!std::filesystem::exists(filePath, ec)) {
        report.status = report.legacyDetected
                            ? StatsLoadStatus::LegacyBackedUpFresh
                            : StatsLoadStatus::CreatedFresh;
        report.message = report.legacyDetected
                             ? "Legacy stats.dat backed up to stats_legacy.dat.bak; initialized isolated v2 stats"
                             : "Initialized fresh versioned stats store";
        return report;
    }

    std::ifstream in(filePath, std::ios::binary | std::ios::ate);
    if (!in) {
        report.status = StatsLoadStatus::IoError;
        report.message = "Failed to open versioned stats file";
        return report;
    }

    const std::streamsize sz = in.tellg();
    const size_t expectedSize = 12 + 32 + CHAR_COUNT * 7 * 8 + 4; // header(12) + totals(32) + chars(13*56) + crc32(4) = 776B
    if (sz != static_cast<std::streamsize>(expectedSize)) {
        in.close();
        const std::filesystem::path bak = dirPath / ("stats_corrupt_" + timestampSuffix() + ".dat.bak");
        std::filesystem::copy_file(filePath, bak, std::filesystem::copy_options::overwrite_existing, ec);
        report.status = StatsLoadStatus::CorruptBackedUpFresh;
        report.backupPath = bak.u8string();
        report.message = "Versioned stats file size mismatch; backed up and reset";
        Logger::instance().log(LogLevel::Warn, "Stats", report.message);
        return report;
    }

    std::vector<uint8_t> buf(expectedSize);
    in.seekg(0, std::ios::beg);
    if (!in.read(reinterpret_cast<char*>(buf.data()), sz)) {
        report.status = StatsLoadStatus::IoError;
        report.message = "Failed to read versioned stats file";
        return report;
    }
    in.close();

    const uint32_t computedCrc = computeCrc32(buf.data(), expectedSize - 4);
    const uint32_t storedCrc   = readLe32(buf.data() + expectedSize - 4);
    const uint32_t magic       = readLe32(buf.data() + 0);
    const uint32_t rulesetVer  = readLe32(buf.data() + 4);
    const uint32_t schemaVer   = readLe32(buf.data() + 8);

    TeamStatsData parsed{};
    size_t off = 12;
    parsed.redWins      = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
    parsed.blueWins     = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
    parsed.draws        = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
    parsed.totalMatches = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
    for (size_t i = 0; i < CHAR_COUNT; ++i) {
        parsed.chars[i].wins      = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
        parsed.chars[i].games     = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
        parsed.chars[i].survivals = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
        parsed.chars[i].kills     = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
        parsed.chars[i].damage    = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
        parsed.chars[i].rounds    = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
        parsed.chars[i].cards     = static_cast<int64_t>(readLe64(buf.data() + off)); off += 8;
    }

    if (magic != kStatsMagic || rulesetVer != RULESET_VERSION || schemaVer != STATS_SCHEMA_VERSION ||
        computedCrc != storedCrc || !parsed.isSane()) {
        const std::filesystem::path bak = dirPath / ("stats_corrupt_" + timestampSuffix() + ".dat.bak");
        std::filesystem::copy_file(filePath, bak, std::filesystem::copy_options::overwrite_existing, ec);
        report.status = StatsLoadStatus::CorruptBackedUpFresh;
        report.backupPath = bak.u8string();
        report.message = "Versioned stats CRC/version/sanity check failed; backed up and reset";
        Logger::instance().log(LogLevel::Warn, "Stats", report.message);
        return report;
    }

    data_ = parsed;
    report.status = StatsLoadStatus::Ok;
    report.message = "Loaded versioned stats cleanly";
    return report;
}

bool StatsStore::save(const std::string& dataDir) const {
    if (!data_.isSane()) return false;
    const std::string dir = dataDir.empty() ? WalletJournal::defaultDataDir() : dataDir;
    std::error_code ec;
    const std::filesystem::path dirPath = std::filesystem::u8path(dir);
    std::filesystem::create_directories(dirPath, ec);
    if (ec) return false;

    std::vector<uint8_t> buf;
    buf.reserve(800);
    appendLe32(buf, kStatsMagic);
    appendLe32(buf, RULESET_VERSION);
    appendLe32(buf, STATS_SCHEMA_VERSION);
    appendLe64(buf, static_cast<uint64_t>(data_.redWins));
    appendLe64(buf, static_cast<uint64_t>(data_.blueWins));
    appendLe64(buf, static_cast<uint64_t>(data_.draws));
    appendLe64(buf, static_cast<uint64_t>(data_.totalMatches));
    for (size_t i = 0; i < CHAR_COUNT; ++i) {
        appendLe64(buf, static_cast<uint64_t>(data_.chars[i].wins));
        appendLe64(buf, static_cast<uint64_t>(data_.chars[i].games));
        appendLe64(buf, static_cast<uint64_t>(data_.chars[i].survivals));
        appendLe64(buf, static_cast<uint64_t>(data_.chars[i].kills));
        appendLe64(buf, static_cast<uint64_t>(data_.chars[i].damage));
        appendLe64(buf, static_cast<uint64_t>(data_.chars[i].rounds));
        appendLe64(buf, static_cast<uint64_t>(data_.chars[i].cards));
    }
    const uint32_t crc = computeCrc32(buf.data(), buf.size());
    appendLe32(buf, crc);

    const std::filesystem::path finalPath = dirPath / versionedFileName();
    const std::filesystem::path tmpPath   = dirPath / (versionedFileName() + ".tmp");

#ifdef _WIN32
    const std::wstring wTmp   = utf8ToWideStats(tmpPath.u8string());
    const std::wstring wFinal = utf8ToWideStats(finalPath.u8string());

    HANDLE h = CreateFileW(wTmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    size_t writtenTotal = 0;
    bool ok = true;
    while (writtenTotal < buf.size()) {
        DWORD writtenNow = 0;
        const DWORD chunk = static_cast<DWORD>(buf.size() - writtenTotal);
        if (!WriteFile(h, buf.data() + writtenTotal, chunk, &writtenNow, nullptr) || writtenNow == 0) {
            ok = false;
            break;
        }
        writtenTotal += static_cast<size_t>(writtenNow);
    }
    if (ok && !FlushFileBuffers(h)) ok = false;
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(wTmp.c_str());
        return false;
    }
    if (!MoveFileExW(wTmp.c_str(), wFinal.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(wTmp.c_str());
        return false;
    }
    return true;
#else
    const std::string tmpStr   = tmpPath.u8string();
    const std::string finalStr = finalPath.u8string();
    const std::string dirStr   = dirPath.u8string();

    int fd = -1;
    do {
        fd = ::open(tmpStr.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, static_cast<mode_t>(0644));
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        const int e = errno;
        Logger::instance().log(LogLevel::Error, "Stats",
                               "StatsStore::save open tmp failed, errno=" + std::to_string(e) +
                               " (" + std::strerror(e) + ")");
        return false;
    }

    size_t writtenTotal = 0;
    bool ok = true;
    int ioErr = 0;
    while (writtenTotal < buf.size()) {
        ssize_t writtenNow = 0;
        do {
            writtenNow = ::write(fd, buf.data() + writtenTotal, buf.size() - writtenTotal);
        } while (writtenNow < 0 && errno == EINTR);
        if (writtenNow <= 0) {
            ioErr = (writtenNow < 0) ? errno : EIO;
            ok = false;
            break;
        }
        writtenTotal += static_cast<size_t>(writtenNow);
    }

    if (ok) {
        int syncRc = 0;
        do {
            syncRc = ::fsync(fd);
        } while (syncRc < 0 && errno == EINTR);
        if (syncRc < 0) {
            ioErr = errno;
            ok = false;
        }
    }

    if (::close(fd) < 0 && ok) {
        ioErr = errno;
        ok = false;
    }

    if (!ok) {
        ::unlink(tmpStr.c_str());
        Logger::instance().log(LogLevel::Error, "Stats",
                               "StatsStore::save write/fsync/close tmp failed, errno=" +
                               std::to_string(ioErr) + " (" + std::strerror(ioErr) + ")");
        return false;
    }

    if (::rename(tmpStr.c_str(), finalStr.c_str()) != 0) {
        const int e = errno;
        ::unlink(tmpStr.c_str());
        Logger::instance().log(LogLevel::Error, "Stats",
                               "StatsStore::save rename failed, errno=" + std::to_string(e) +
                               " (" + std::strerror(e) + ")");
        return false;
    }

    int dirFlags = O_RDONLY | O_CLOEXEC;
#ifdef O_DIRECTORY
    dirFlags |= O_DIRECTORY;
#endif
    int dirFd = -1;
    do {
        dirFd = ::open(dirStr.c_str(), dirFlags);
    } while (dirFd < 0 && errno == EINTR);
    if (dirFd >= 0) {
        int dirSyncRc = 0;
        do {
            dirSyncRc = ::fsync(dirFd);
        } while (dirSyncRc < 0 && errno == EINTR);
        const int dirSyncErr = (dirSyncRc < 0) ? errno : 0;
        ::close(dirFd);
        if (dirSyncRc < 0 &&
            dirSyncErr != EINVAL &&
            dirSyncErr != EROFS &&
            dirSyncErr != EOPNOTSUPP
#if defined(ENOTSUP) && (ENOTSUP != EOPNOTSUPP)
            && dirSyncErr != ENOTSUP
#endif
            ) {
            Logger::instance().log(LogLevel::Error, "Stats",
                                   "StatsStore::save parent directory fsync failed, errno=" +
                                   std::to_string(dirSyncErr) + " (" + std::strerror(dirSyncErr) + ")");
            return false;
        }
    } else {
        const int e = errno;
        if (e != EINVAL && e != EACCES && e != EOPNOTSUPP
#if defined(ENOTSUP) && (ENOTSUP != EOPNOTSUPP)
            && e != ENOTSUP
#endif
            ) {
            Logger::instance().log(LogLevel::Error, "Stats",
                                   "StatsStore::save open parent directory for fsync failed, errno=" +
                                   std::to_string(e) + " (" + std::strerror(e) + ")");
            return false;
        }
    }
    return true;
#endif
}

bool StatsStore::recordMatch(const MatchResult& result) {
    // 严格规则：仅统计有效完成的 TeamBattle 对局；步数熔断作废严禁入账统计
    if (result.mode != MatchMode::TeamBattle) return false;
    if (result.termination != MatchTermination::Normal &&
        result.termination != MatchTermination::RoundLimit) {
        return false;
    }

    data_.totalMatches += 1;
    if (result.isDraw) {
        data_.draws += 1;
    } else if (result.winnerTeam == TeamId::Red) {
        data_.redWins += 1;
    } else if (result.winnerTeam == TeamId::Blue) {
        data_.blueWins += 1;
    } else {
        data_.draws += 1;
    }

    for (const auto& ps : result.playerStats) {
        const size_t idx = static_cast<size_t>(ps.character);
        if (idx >= CHAR_COUNT) continue;
        auto& entry = data_.chars[idx];
        entry.games += 1;
        if (!result.isDraw && ps.team == result.winnerTeam && result.winnerTeam != TeamId::None) {
            entry.wins += 1;
        }
        if (ps.alive) entry.survivals += 1;
        entry.kills  += ps.accumKills;
        entry.damage += ps.accumDamage;
        entry.rounds += ps.accumRounds;
        entry.cards  += ps.accumCards;
    }
    return true;
}

std::vector<SettleRecord> SettlementManager::settleBets(const MatchResult& matchResult,
                                                        const std::vector<BetRecord>& bets) {
    std::vector<SettleRecord> out;
    out.reserve(bets.size());

    const bool aborted = (matchResult.termination == MatchTermination::AbortedByStepCap ||
                          matchResult.termination == MatchTermination::Ongoing);

    for (const auto& b : bets) {
        SettleRecord r{};
        r.gamblerId        = b.gamblerId;
        r.name             = b.name;
        r.choice           = b.choice;
        r.betAmount        = b.amount;
        r.lockedOddsTenths = b.lockedOddsTenths;

        if (aborted) {
            r.refunded = true;
            r.won      = false;
            r.payout   = b.amount; // 全额退还本金
        } else if (matchResult.isDraw) {
            // 修复 B-15：真平局时押平局按 5.0x 派彩，红/蓝输
            r.won    = (b.choice == BetChoice::Draw);
            r.payout = r.won ? OddsCalculator::computePayout(b.amount, b.lockedOddsTenths) : 0;
        } else {
            const BetChoice winningChoice =
                (matchResult.winnerTeam == TeamId::Red)
                    ? BetChoice::Red
                    : ((matchResult.winnerTeam == TeamId::Blue) ? BetChoice::Blue : BetChoice::None);
            r.won    = (b.choice != BetChoice::None && b.choice == winningChoice);
            r.payout = r.won ? OddsCalculator::computePayout(b.amount, b.lockedOddsTenths) : 0;
        }

        out.push_back(std::move(r));
    }
    return out;
}

BattleTitle SettlementManager::generateTitle(const MatchResult& matchResult,
                                             const std::vector<std::string>& battleLog,
                                             std::mt19937_64& commentaryRng) {
    BattleTitle bt{};

    if (matchResult.termination == MatchTermination::AbortedByStepCap) {
        bt.mainTitle = "步数熔断！本局异常中止并作废";
        bt.subTitle  = "所有锁单本金已自动全额退还，本局不计入胜率统计";
        bt.mvpName   = "无";
        bt.mvpChar   = CHAR_NONE;
        return bt;
    }

    // 使用真实 PlayerMatchStats 计算 MVP（胜方加分 + 伤害×4 + 击杀×8 + 存活×5 + 牌数）
    int bestScore = -1000000;
    PigCharacter bestChar = CHAR_NONE;
    for (const auto& ps : matchResult.playerStats) {
        int sc = ps.accumDamage * 4 + ps.accumKills * 8 + ps.accumCards + (ps.alive ? 5 : 0);
        if (!matchResult.isDraw && ps.team == matchResult.winnerTeam) sc += 10;
        if (sc > bestScore) {
            bestScore = sc;
            bestChar  = ps.character;
        }
    }
    bt.mvpChar = bestChar;
    bt.mvpName = charName(bestChar);

    if (matchResult.isDraw) {
        bt.mainTitle = "世纪平局！红蓝两队拼至最后一刻不分高下";
        bt.subTitle  = "历经 " + std::to_string(matchResult.roundsPlayed) +
                       " 轮鏖战，押平局的观众喜提 5.0x 大奖！";
        return bt;
    }

    const char* winnerName = (matchResult.winnerTeam == TeamId::Red) ? "红队" : "蓝队";
    const char* loserName  = (matchResult.winnerTeam == TeamId::Red) ? "蓝队" : "红队";

    bool cuipiDied = false;
    bool yuqiuMissed = false;
    int damageEvents = 0;
    for (const auto& line : battleLog) {
        if (line.find("脆皮猪") != std::string::npos && line.find("阵亡") != std::string::npos) {
            cuipiDied = true;
        }
        if (line.find("羽球猪") != std::string::npos && line.find("下网") != std::string::npos) {
            yuqiuMissed = true;
        }
        if (line.find("伤害") != std::string::npos) {
            ++damageEvents;
        }
    }

    const int tmpl = static_cast<int>(randBounded(commentaryRng, 6));
    if (cuipiDied && tmpl < 3) {
        bt.mainTitle = "脆皮猪一碰就碎，爆金币炸翻全场！";
        bt.subTitle  = std::string(winnerName) + "笑纳大礼，" + loserName + "欲哭无泪";
    } else if (yuqiuMissed && tmpl < 3) {
        bt.mainTitle = "羽球猪全场扣杀下网，节目效果拉满";
        bt.subTitle  = std::string(winnerName) + "轻松拿下，" + loserName + "遗憾退场";
    } else if (matchResult.roundsPlayed <= 5) {
        bt.mainTitle = bt.mvpName + "率领" + std::string(winnerName) + "闪电打卡下班！";
        bt.subTitle  = "仅用 " + std::to_string(matchResult.roundsPlayed) + " 轮便结束战斗，实力碾压";
    } else if (matchResult.roundsPlayed >= 15) {
        bt.mainTitle = "鏖战 " + std::to_string(matchResult.roundsPlayed) + " 轮！" +
                       std::string(winnerName) + "惊险险胜";
        bt.subTitle  = "双方拼至最后一兵一卒，堪称经典";
    } else if (damageEvents > 20) {
        bt.mainTitle = "高能对攻！全场激战 " + std::to_string(damageEvents) + " 次伤害";
        bt.subTitle  = std::string(winnerName) + "火力全开，" + loserName + "难以招架";
    } else {
        bt.mainTitle = std::string(winnerName) + "稳扎稳打，由【" + bt.mvpName + "】带队取胜";
        bt.subTitle  = std::string(loserName) + "尽力了，下把再来";
    }
    return bt;
}

} // namespace pig
