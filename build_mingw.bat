@echo off
setlocal

echo ========================================
echo   PigCountryKill - MinGW build
echo ========================================

set "GPP="
if exist "C:\msys64\mingw64\bin\g++.exe" (
    set "GPP=C:\msys64\mingw64\bin\g++.exe"
    set "PATH=C:\msys64\mingw64\bin;%PATH%"
)
if "%GPP%"=="" (
    if exist "C:\Program Files (x86)\Dev-Cpp\MinGW64\bin\g++.exe" (
        set "GPP=C:\Program Files (x86)\Dev-Cpp\MinGW64\bin\g++.exe"
        set "PATH=C:\Program Files (x86)\Dev-Cpp\MinGW64\bin;%PATH%"
    )
)
if "%GPP%"=="" (
    echo MinGW compiler not found. Install MSYS2 or Dev-Cpp with MinGW.
    exit /b 1
)

echo Compiler: %GPP%
set "OUTEXE=PigCountryKill_v1.72.exe"
"%GPP%" -O2 -std=c++17 -fexec-charset=UTF-8 -finput-charset=UTF-8 main.cpp game_engine.cpp ai_engine.cpp ui_render.cpp ui_window.cpp characters.cpp team_battle.cpp betting_system.cpp betting_round.cpp commentary.cpp settlement.cpp -lgdiplus -lcomctl32 -mwindows -municode -static -o "%OUTEXE%"
if errorlevel 1 (
    echo Build failed.
    exit /b 1
)

echo Build succeeded: %OUTEXE%
exit /b 0
