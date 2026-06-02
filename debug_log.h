#pragma once
#include <cstdio>

// 诊断日志（已开启，需要关闭时把 #if 1 改成 #if 0）
#if 1
inline void crashLog(const char* file, int line, const char* msg) {
    FILE* f = fopen("crash.log", "a");
    if (f) {
        fprintf(f, "[%s:%d] %s\n", file, line, msg);
        fclose(f);
    }
}
#define DBG(msg) crashLog(__FILE__, __LINE__, msg)
#else
#define DBG(msg) ((void)0)
#endif
