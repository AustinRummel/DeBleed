@echo off
REM DeBleed Launcher
title DeBleed Launcher

echo ========================================
echo   DeBleed - Drum Bleed Remover
echo ========================================
echo.

REM Check if the executable exists
if not exist "%~dp0build\bin\DeBleed.exe" (
    echo ERROR: DeBleed.exe not found!
    echo.
    echo Please build the project first:
    echo   1. Open MSYS2 MINGW64 terminal
    echo   2. Run: cd /c/Users/rumme/Desktop/Music/Plugins/DeBleed/build
    echo   3. Run: cmake --build .
    echo.
    pause
    exit /b 1
)

echo Starting DeBleed...
echo.

REM Set PATH to include MSYS2 libraries
set PATH=C:\msys64\mingw64\bin;%PATH%

REM Run the executable directly
"%~dp0build\bin\DeBleed.exe"

echo.
echo DeBleed has closed.
pause
