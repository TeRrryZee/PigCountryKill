#pragma once
#include <iostream>
#include <sstream>
#include <string>

#if defined(_MSC_VER) && defined(_DEBUG) && defined(PIG_CRT_LEAK_CHECK)
#define _CRTDBG_MAP_ALLOC
#include <crtdbg.h>
#endif

namespace pig_test {

inline int& failureCount() {
    static int cnt = 0;
    return cnt;
}

inline int& checkCount() {
    static int cnt = 0;
    return cnt;
}

inline void check(bool cond, const std::string& msg, const char* file, int line) {
    checkCount()++;
    if (!cond) {
        failureCount()++;
        if (failureCount() <= 60) {
            std::cerr << "[FAIL] " << file << ":" << line << " - " << msg << "\n";
        }
    }
}

#define PIG_CHECK(cond, msg) ::pig_test::check((cond), (msg), __FILE__, __LINE__)

struct LeakGuard {
#if defined(_MSC_VER) && defined(_DEBUG) && defined(PIG_CRT_LEAK_CHECK)
    _CrtMemState before{};
    LeakGuard() {
        _CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
        _CrtMemCheckpoint(&before);
    }
    bool verifyZeroLeaks() {
        _CrtMemState after{}, diff{};
        _CrtMemCheckpoint(&after);
        if (_CrtMemDifference(&diff, &before, &after) != 0) {
            std::cerr << "[FAIL] CRT memory leak detected: "
                      << diff.lCounts[_NORMAL_BLOCK] << " normal blocks, "
                      << diff.lSizes[_NORMAL_BLOCK] << " bytes\n";
            _CrtMemDumpStatistics(&diff);
            return false;
        }
        return true;
    }
#else
    bool verifyZeroLeaks() { return true; }
#endif
};

} // namespace pig_test
