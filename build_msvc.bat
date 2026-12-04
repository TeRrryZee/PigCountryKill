@echo off
setlocal

echo ========================================
echo   PigCountryKill v2.0 - MSVC CMake Build
echo ========================================

if exist "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" (
    set "PATH=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
)

if exist "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
    call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
)

where cmake >nul 2>nul
if errorlevel 1 (
    echo [ERROR] cmake not found on PATH.
    exit /b 1
)

cmake --preset msvc-release
if errorlevel 1 exit /b 1

cmake --build build/msvc-release --target PigCountryKill_v2.0
if errorlevel 1 exit /b 1

copy /Y "build\msvc-release\PigCountryKill_v2.0.exe" "PigCountryKill_v2.0.exe" >nul
echo Build succeeded: PigCountryKill_v2.0.exe
exit /b 0
