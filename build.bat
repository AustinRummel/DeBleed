@echo off
setlocal
echo Building DeBleed...

set "ROOT_DIR=%~dp0"
cd /d "%ROOT_DIR%"

if "%DEBLEED_USE_JUCE%"=="" set "DEBLEED_USE_JUCE=ON"

set "HAS_WINGET=0"
where winget >nul 2>nul && set "HAS_WINGET=1"

call :ensure_cmake
if errorlevel 1 goto :fail

call :ensure_python_and_demucs
if errorlevel 1 goto :fail

if /I "%DEBLEED_USE_JUCE%"=="ON" (
    call :ensure_vs_build_tools
    if errorlevel 1 goto :fail
)

if exist build\CMakeCache.txt del /f /q build\CMakeCache.txt >nul 2>nul
if exist build\CMakeFiles rmdir /s /q build\CMakeFiles >nul 2>nul
if exist build\_deps rmdir /s /q build\_deps >nul 2>nul

if not exist build mkdir build
cd build

if /I "%DEBLEED_USE_JUCE%"=="ON" (
    echo Configuring JUCE build with Visual Studio toolchain...
    cmake -G "Visual Studio 17 2022" -A x64 ^
        -DDEBLEED_USE_JUCE=ON ^
        ..
    if errorlevel 1 (
        echo CMake configuration failed!
        pause
        exit /b 1
    )

    cmake --build . --config Release
    if errorlevel 1 (
        echo Build failed!
        pause
        exit /b 1
    )

    echo.
    echo Build successful!
    echo Executable: build\bin\Release\DeBleed.exe
    echo.
) else (
    set "MINGW_BIN=C:\msys64\mingw64\bin"

    if not exist "%MINGW_BIN%\gcc.exe" (
            echo Error: gcc.exe not found at %MINGW_BIN%
            pause
            exit /b 1
    )

    set "PATH=%MINGW_BIN%;%PATH%"
    set "CC=%MINGW_BIN%\gcc.exe"
    set "CXX=%MINGW_BIN%\g++.exe"

    cmake -G "MinGW Makefiles" ^
        -DCMAKE_MAKE_PROGRAM=%MINGW_BIN%\mingw32-make.exe ^
        -DCMAKE_C_COMPILER=%MINGW_BIN%\gcc.exe ^
        -DCMAKE_CXX_COMPILER=%MINGW_BIN%\g++.exe ^
        -DDEBLEED_USE_JUCE=OFF ^
        ..
    if errorlevel 1 (
        echo CMake configuration failed!
        pause
        exit /b 1
    )

    cmake --build .
    if errorlevel 1 (
        echo Build failed!
        pause
        exit /b 1
    )

    echo.
    echo Build successful!
    echo Executable: build\bin\DeBleed.exe
    echo.
)
pause
endlocal
exit /b 0

:ensure_cmake
where cmake >nul 2>nul
if not errorlevel 1 (
    echo CMake found.
    exit /b 0
)

echo CMake not found.
if "%HAS_WINGET%"=="1" (
    echo Installing CMake via winget...
    winget install -e --id Kitware.CMake --accept-package-agreements --accept-source-agreements
    where cmake >nul 2>nul
    if not errorlevel 1 (
        echo CMake installed.
        exit /b 0
    )
)

echo Error: CMake is required but could not be installed automatically.
exit /b 1

:ensure_python_and_demucs
set "PYTHON_CMD="

where py >nul 2>nul
if not errorlevel 1 set "PYTHON_CMD=py -3"

if "%PYTHON_CMD%"=="" (
    where python >nul 2>nul
    if not errorlevel 1 set "PYTHON_CMD=python"
)

if "%PYTHON_CMD%"=="" (
    echo Python not found.
    if "%HAS_WINGET%"=="1" (
        echo Installing Python via winget...
        winget install -e --id Python.Python.3.11 --accept-package-agreements --accept-source-agreements
        where py >nul 2>nul
        if not errorlevel 1 set "PYTHON_CMD=py -3"
        if "%PYTHON_CMD%"=="" (
            where python >nul 2>nul
            if not errorlevel 1 set "PYTHON_CMD=python"
        )
    )
)

if "%PYTHON_CMD%"=="" (
    echo Error: Python is required for optional external Demucs support.
    exit /b 1
)

if not exist .venv (
    echo Creating Python virtual environment in .venv ...
    %PYTHON_CMD% -m venv .venv
    if errorlevel 1 (
        echo Error: Failed to create virtual environment.
        exit /b 1
    )
)

echo Installing/updating pip and demucs in .venv ...
call .venv\Scripts\python.exe -m pip install --upgrade pip
if errorlevel 1 (
    echo Error: Failed to upgrade pip.
    exit /b 1
)

call .venv\Scripts\python.exe -m pip install --upgrade demucs
if errorlevel 1 (
    echo Warning: Demucs installation failed. The app will still build, but external Demucs mode may be unavailable.
) else (
    echo Demucs installed in local .venv.
)

exit /b 0

:ensure_vs_build_tools
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath >nul 2>nul
    if not errorlevel 1 (
        echo Visual Studio C++ Build Tools found.
        exit /b 0
    )
)

echo Visual Studio C++ Build Tools not found.
if "%HAS_WINGET%"=="1" (
    echo Installing Visual Studio 2022 Build Tools with C++ workload via winget...
    winget install -e --id Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" --accept-package-agreements --accept-source-agreements
)

if exist "%VSWHERE%" (
    "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath >nul 2>nul
    if not errorlevel 1 (
        echo Visual Studio C++ Build Tools installed.
        exit /b 0
    )
)

echo Error: Visual Studio C++ Build Tools are required for JUCE build.
exit /b 1

:fail
echo.
echo Build setup failed. Please resolve the errors above and run build.bat again.
pause
endlocal
exit /b 1
