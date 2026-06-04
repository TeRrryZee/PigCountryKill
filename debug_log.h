#pragma once
#include <cstdio>

inline void crashLog(const char* file, int line, const char* msg) {
    FILE* f = fopen("crash.log", "a");
    if (f) {
        fprintf(f, "[%s:%d] %s\n", file, line, msg);
        fclose(f);
    }
}

#ifndef PIGCOUNTRYKILL_ENABLE_DEBUG_LOG
#define PIGCOUNTRYKILL_ENABLE_DEBUG_LOG 0
#endif

#if PIGCOUNTRYKILL_ENABLE_DEBUG_LOG
#define DBG(msg) crashLog(__FILE__, __LINE__, msg)
#else
#define DBG(msg) ((void)0)
#endif
