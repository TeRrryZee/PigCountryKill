@echo off
setlocal

set GPP=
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
    echo MinGW compiler not found.
    exit /b 1
)

set "OUTEXE=%TEMP%\PigCountryKill_smoke_tests.exe"
"%GPP%" -O2 -std=c++17 -Wall -Wextra -Werror=overflow -fexec-charset=UTF-8 -finput-charset=UTF-8 tests\smoke_simulation.cpp game_engine.cpp ai_engine.cpp characters.cpp team_battle.cpp betting_system.cpp betting_round.cpp commentary.cpp settlement.cpp -o "%OUTEXE%"
if errorlevel 1 exit /b 1

"%OUTEXE%"
