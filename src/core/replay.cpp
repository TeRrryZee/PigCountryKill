#include "core/replay.h"

#include <fstream>
#include <sstream>

namespace pig {

namespace {

std::string escapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

bool extractU64(const std::string& line, const std::string& key, uint64_t& out) {
    const std::string needle = "\"" + key + "\":";
    const size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    size_t p = pos + needle.size();
    while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p;
    if (p >= line.size()) return false;
    try {
        out = std::stoull(line.substr(p));
        return true;
    } catch (...) {
        return false;
    }
}

bool extractI32(const std::string& line, const std::string& key, int& out) {
    const std::string needle = "\"" + key + "\":";
    const size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    size_t p = pos + needle.size();
    while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p;
    if (p >= line.size()) return false;
    try {
        out = std::stoi(line.substr(p));
        return true;
    } catch (...) {
        return false;
    }
}

bool extractString(const std::string& line, const std::string& key, std::string& out) {
    const std::string needle = "\"" + key + "\":\"";
    const size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    size_t p = pos + needle.size();
    std::string res;
    while (p < line.size() && line[p] != '\"') {
        if (line[p] == '\\' && p + 1 < line.size()) {
            ++p;
            if (line[p] == 'n') res.push_back('\n');
            else if (line[p] == 'r') res.push_back('\r');
            else if (line[p] == 't') res.push_back('\t');
            else res.push_back(line[p]);
        } else {
            res.push_back(line[p]);
        }
        ++p;
    }
    if (p >= line.size()) return false;
    out = std::move(res);
    return true;
}

bool extractIntArray(const std::string& line, const std::string& key, std::vector<int>& out) {
    const std::string needle = "\"" + key + "\":[";
    const size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    const size_t end = line.find(']', pos + needle.size());
    if (end == std::string::npos) return false;
    out.clear();
    std::string body = line.substr(pos + needle.size(), end - (pos + needle.size()));
    std::stringstream ss(body);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (item.empty()) continue;
        try {
            out.push_back(std::stoi(item));
        } catch (...) {
            return false;
        }
    }
    return true;
}

} // namespace

bool ReplayLog::saveToFile(const std::string& path, std::string* error) const {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        if (error) *error = "failed to open replay file for write: " + path;
        return false;
    }

    auto writeIntArr = [&](const char* key, const auto& vec) {
        out << "\"" << key << "\":[";
        for (size_t i = 0; i < vec.size(); ++i) {
            if (i > 0) out << ",";
            out << static_cast<int>(vec[i]);
        }
        out << "]";
    };

    out << "{\"record\":\"header\""
        << ",\"rulesetVersion\":" << header.rulesetVersion
        << ",\"replaySchemaVersion\":" << header.replaySchemaVersion
        << ",\"rngAlgoVersion\":" << header.rngAlgoVersion
        << ",\"rngAlgoName\":\"" << escapeJson(header.rngAlgoName) << "\""
        << ",\"aiPolicyName\":\"" << escapeJson(header.aiPolicyName) << "\""
        << ",\"aiPolicyVersion\":" << header.aiPolicyVersion
        << ",\"maxDepth\":" << header.searchBudget.maxDepth
        << ",\"maxNodes\":" << header.searchBudget.maxNodes
        << ",\"maxMs\":" << header.searchBudget.maxMs
        << ",\"deterministicMode\":" << (header.searchBudget.deterministicMode ? 1 : 0)
        << ",\"matchId\":" << header.matchId
        << ",\"mode\":" << static_cast<int>(header.mode)
        << ",\"masterSeed\":" << header.masterSeed
        << ",\"gameSubSeed\":" << header.gameSubSeed
        << ",\"playerCount\":" << header.playerCount
        << ",\"maxRounds\":" << header.maxRounds << ",";
    writeIntArr("chars", header.initialCharacters);
    out << ",";
    writeIntArr("ids", header.initialIdentities);
    out << ",";
    writeIntArr("teams", header.initialTeams);
    out << "}\n";

    for (const auto& entry : commands) {
        out << "{\"record\":\"cmd\""
            << ",\"step\":" << entry.stepIndex
            << ",\"type\":" << static_cast<int>(entry.command.type)
            << ",\"actor\":" << static_cast<int>(entry.command.actor)
            << ",\"card\":" << static_cast<int>(entry.command.cardId)
            << ",\"target\":" << static_cast<int>(entry.command.target.value_or(kNoPlayer))
            << ",\"target2\":" << static_cast<int>(entry.command.secondaryTarget.value_or(kNoPlayer))
            << ",\"asType\":" << static_cast<int>(static_cast<unsigned char>(entry.command.asType))
            << ",\"skill\":" << static_cast<int>(entry.command.skill)
            << ",\"hitTimeFuse\":" << (entry.hitTimeFuse ? 1 : 0)
            << "}\n";
    }

    out << "{\"record\":\"footer\""
        << ",\"termination\":" << static_cast<int>(footer.termination)
        << ",\"isDraw\":" << (footer.isDraw ? 1 : 0)
        << ",\"winnerTeam\":" << static_cast<int>(footer.winnerTeam)
        << ",\"winnerLabel\":\"" << escapeJson(footer.winnerLabel) << "\""
        << ",\"roundsPlayed\":" << footer.roundsPlayed
        << ",\"totalSteps\":" << footer.totalSteps
        << ",\"finalStateHash\":" << footer.finalStateHash
        << "}\n";

    out.flush();
    if (!out.good()) {
        if (error) *error = "I/O error writing replay file: " + path;
        return false;
    }
    return true;
}

bool ReplayLog::loadFromFile(const std::string& path, ReplayLog& outLog, std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return fail("failed to open replay file: " + path);

    outLog = ReplayLog{};
    bool sawHeader = false;
    bool sawFooter = false;
    std::string line;

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        std::string recType;
        if (!extractString(line, "record", recType)) return fail("missing record type");

        if (recType == "header") {
            uint64_t rv = 0, sv = 0, av = 0, pv = 0;
            int mode = 0, det = 1;
            if (!extractU64(line, "rulesetVersion", rv) ||
                !extractU64(line, "replaySchemaVersion", sv) ||
                !extractU64(line, "rngAlgoVersion", av)) {
                return fail("missing version fields in replay header");
            }
            if (rv != RULESET_VERSION) {
                return fail("incompatible rulesetVersion: got " + std::to_string(rv) +
                            ", expected " + std::to_string(RULESET_VERSION));
            }
            if (sv != REPLAY_SCHEMA_VERSION) {
                return fail("incompatible replaySchemaVersion: got " + std::to_string(sv) +
                            ", expected " + std::to_string(REPLAY_SCHEMA_VERSION));
            }
            if (av != RNG_ALGO_VERSION) {
                return fail("incompatible rngAlgoVersion: got " + std::to_string(av) +
                            ", expected " + std::to_string(RNG_ALGO_VERSION));
            }
            outLog.header.rulesetVersion = static_cast<uint32_t>(rv);
            outLog.header.replaySchemaVersion = static_cast<uint32_t>(sv);
            outLog.header.rngAlgoVersion = static_cast<uint32_t>(av);
            (void)extractString(line, "rngAlgoName", outLog.header.rngAlgoName);
            (void)extractString(line, "aiPolicyName", outLog.header.aiPolicyName);
            if (extractU64(line, "aiPolicyVersion", pv)) {
                outLog.header.aiPolicyVersion = static_cast<uint32_t>(pv);
            }
            (void)extractI32(line, "maxDepth", outLog.header.searchBudget.maxDepth);
            (void)extractI32(line, "maxNodes", outLog.header.searchBudget.maxNodes);
            (void)extractI32(line, "maxMs", outLog.header.searchBudget.maxMs);
            if (extractI32(line, "deterministicMode", det)) {
                outLog.header.searchBudget.deterministicMode = (det != 0);
            }
            if (!extractU64(line, "matchId", outLog.header.matchId) ||
                !extractI32(line, "mode", mode) ||
                !extractU64(line, "masterSeed", outLog.header.masterSeed) ||
                !extractU64(line, "gameSubSeed", outLog.header.gameSubSeed) ||
                !extractI32(line, "playerCount", outLog.header.playerCount) ||
                !extractI32(line, "maxRounds", outLog.header.maxRounds)) {
                return fail("corrupt replay header fields");
            }
            outLog.header.mode = static_cast<MatchMode>(mode);
            std::vector<int> chars, ids, teams;
            if (!extractIntArray(line, "chars", chars) ||
                !extractIntArray(line, "ids", ids) ||
                !extractIntArray(line, "teams", teams)) {
                return fail("corrupt replay initial lineup");
            }
            for (int v : chars) outLog.header.initialCharacters.push_back(static_cast<PigCharacter>(v));
            for (int v : ids)   outLog.header.initialIdentities.push_back(static_cast<Identity>(v));
            for (int v : teams) outLog.header.initialTeams.push_back(static_cast<TeamId>(v));
            sawHeader = true;
        } else if (recType == "cmd") {
            ReplayCommandEntry e{};
            int tp = 0, actor = 0, card = 255, tgt = 0, tgt2 = 0, asT = 0, sk = 0, fuse = 0;
            if (!extractI32(line, "step", e.stepIndex) ||
                !extractI32(line, "type", tp) ||
                !extractI32(line, "actor", actor) ||
                !extractI32(line, "card", card) ||
                !extractI32(line, "target", tgt) ||
                !extractI32(line, "target2", tgt2) ||
                !extractI32(line, "asType", asT) ||
                !extractI32(line, "skill", sk) ||
                !extractI32(line, "hitTimeFuse", fuse)) {
                return fail("corrupt replay command entry");
            }
            e.command.type = static_cast<CommandType>(tp);
            e.command.actor = static_cast<PlayerId>(actor);
            e.command.cardId = static_cast<CardId>(card);
            if (tgt > 0) e.command.target = static_cast<PlayerId>(tgt);
            if (tgt2 > 0) e.command.secondaryTarget = static_cast<PlayerId>(tgt2);
            e.command.asType = static_cast<char>(asT);
            e.command.skill = static_cast<SkillChoice>(sk);
            e.hitTimeFuse = (fuse != 0);
            outLog.commands.push_back(e);
        } else if (recType == "footer") {
            int term = 0, draw = 0, wt = 0;
            if (!extractI32(line, "termination", term) ||
                !extractI32(line, "isDraw", draw) ||
                !extractI32(line, "winnerTeam", wt) ||
                !extractString(line, "winnerLabel", outLog.footer.winnerLabel) ||
                !extractI32(line, "roundsPlayed", outLog.footer.roundsPlayed) ||
                !extractI32(line, "totalSteps", outLog.footer.totalSteps) ||
                !extractU64(line, "finalStateHash", outLog.footer.finalStateHash)) {
                return fail("corrupt replay footer");
            }
            outLog.footer.termination = static_cast<MatchTermination>(term);
            outLog.footer.isDraw = (draw != 0);
            outLog.footer.winnerTeam = static_cast<TeamId>(wt);
            sawFooter = true;
        }
    }

    if (!sawHeader || !sawFooter) {
        return fail("incomplete replay file (missing header or footer)");
    }
    return true;
}

} // namespace pig
