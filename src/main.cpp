#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "core/logger.h"
#include "ui/ui_window.h"

namespace {

std::string wideToUtf8Main(const wchar_t* ws) {
    if (!ws || !*ws) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws, -1, &out[0], n, nullptr, nullptr);
    return out;
}

void enablePerMonitorV2DpiFallback() {
    // 优先由嵌入的 PerMonitorV2 app.manifest 生效；此动态调用作为兜底保障
    using SetDpiCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        const auto raw = reinterpret_cast<void*>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
        auto fn = reinterpret_cast<SetDpiCtxFn>(raw);
        if (fn) {
            fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }
    }
}

pig::ui::AppLaunchOptions parseCommandLine() {
    pig::ui::AppLaunchOptions opts{};
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return opts;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = wideToUtf8Main(argv[i]);
        if (arg == "--software-render") {
            opts.softwareRender = true;
        } else if (arg == "--perf-probe") {
            opts.perfProbe = true;
        } else if (arg == "--verify-assets") {
            opts.verifyAssets = true;
        } else if (arg == "--perf-frames" && i + 1 < argc) {
            opts.perfFrames = std::max(30, std::atoi(wideToUtf8Main(argv[++i]).c_str()));
        } else if (arg == "--perf-out" && i + 1 < argc) {
            opts.perfOutPath = wideToUtf8Main(argv[++i]);
        } else if (arg == "--screenshot-suite" && i + 1 < argc) {
            opts.screenshotDir = wideToUtf8Main(argv[++i]);
        } else if (arg == "--data-dir" && i + 1 < argc) {
            opts.dataDir = wideToUtf8Main(argv[++i]);
        } else if (arg == "--assets-dir" && i + 1 < argc) {
            opts.assetsDir = wideToUtf8Main(argv[++i]);
        }
    }
    LocalFree(argv);
    return opts;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    enablePerMonitorV2DpiFallback();

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const auto opts = parseCommandLine();

    // 限量轮转日志（修复 B-16：彻底杜绝 570MB 无限制写盘）
    pig::Logger::instance().setLevel(pig::LogLevel::Warn);
    if (!opts.perfProbe && !opts.verifyAssets && opts.screenshotDir.empty()) {
        pig::Logger::instance().configureFile("pig_v2.log", 2 * 1024 * 1024);
    }

    int exitCode = 0;
    {
        pig::ui::AppWindow app;
        if (!app.create(hInst, nCmdShow, opts)) {
            exitCode = 1;
        } else if (opts.verifyAssets) {
            exitCode = app.runVerifyAssets();
        } else if (opts.perfProbe) {
            exitCode = app.runPerfProbe(opts.perfFrames);
        } else if (!opts.screenshotDir.empty()) {
            exitCode = app.runScreenshotSuite(opts.screenshotDir);
        } else {
            exitCode = app.runMessageLoop();
        }
    }

    if (SUCCEEDED(comHr)) {
        CoUninitialize();
    }
    return exitCode;
}
