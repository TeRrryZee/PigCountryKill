@echo off
echo ========================================
echo   猪国杀 - 编译打包
echo ========================================
cl /EHsc /O2 /std:c++17 main.cpp game_engine.cpp ai_engine.cpp ui_render.cpp ui_window.cpp gdi32.lib gdiplus.lib /Fe:PigCountryKill.exe
if %ERRORLEVEL% EQU 0 (
    echo.
    echo ========================================
    echo   编译成功！生成 PigCountryKill.exe
    echo ========================================
) else (
    echo.
    echo 编译失败，请检查错误信息
)
pause
