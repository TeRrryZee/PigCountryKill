@echo off
echo ========================================
echo   猪国杀 - 编译打包 (MinGW)
echo ========================================

:: 查找 MinGW 编译器
set GPP=
if exist "C:\msys64\mingw64\bin\g++.exe" (
    set GPP=C:\msys64\mingw64\bin\g++.exe
    set "PATH=C:\msys64\mingw64\bin;%PATH%"
)
if "%GPP%"=="" (
    if exist "C:\Program Files (x86)\Dev-Cpp\MinGW64\bin\g++.exe" (
        set "GPP=C:\Program Files (x86)\Dev-Cpp\MinGW64\bin\g++.exe"
        set "PATH=C:\Program Files (x86)\Dev-Cpp\MinGW64\bin;%PATH%"
    )
)
if "%GPP%"=="" (
    echo 未找到 MinGW 编译器！
    echo 请安装 MSYS2 或 Dev-Cpp
    pause
    exit /b 1
)

echo 使用编译器: %GPP%
set "OUTEXE=PigCountryKill_v1.71.exe"
"%GPP%" -O2 -std=c++17 -fexec-charset=UTF-8 -finput-charset=UTF-8 main.cpp game_engine.cpp ai_engine.cpp ui_render.cpp ui_window.cpp characters.cpp team_battle.cpp betting_system.cpp betting_round.cpp commentary.cpp settlement.cpp -lgdiplus -lcomctl32 -mwindows -municode -static -o "%OUTEXE%"
if %ERRORLEVEL% EQU 0 (
    echo.
    echo ========================================
    echo   编译成功！生成 %OUTEXE%
    echo ========================================
) else (
    echo.
    echo 编译失败，请检查错误信息
)
pause
