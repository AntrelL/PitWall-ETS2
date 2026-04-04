@echo off
setlocal
cd /d "%~dp0"
echo === PitWall ETS2 - Build ===

:: Auto-detect MSVC vcvarsall
set VCVARS=
for /f "delims=" %%p in ('where /r "%ProgramFiles(x86)%\Microsoft Visual Studio" vcvarsall.bat 2^>nul') do set VCVARS=%%p
if "%VCVARS%"=="" (
    for /f "delims=" %%p in ('where /r "%ProgramFiles%\Microsoft Visual Studio" vcvarsall.bat 2^>nul') do set VCVARS=%%p
)
if "%VCVARS%"=="" ( echo [ERROR] MSVC Build Tools not found. & pause & exit /b 1 )

:: Auto-detect CMake
set CMAKE=
for /f "delims=" %%p in ('where cmake 2^>nul') do set CMAKE=%%p
if "%CMAKE%"=="" set CMAKE=C:\Program Files\CMake\bin\cmake.exe
if not exist "%CMAKE%" ( echo [ERROR] CMake not found. & pause & exit /b 1 )

echo.
echo [0/3] Setting up MSVC environment...
call "%VCVARS%" x64
if errorlevel 1 ( echo [ERROR] MSVC setup failed. & pause & exit /b 1 )

echo.
echo [1/3] Downloading WebView2 SDK...
call scripts\download_webview2.bat
if errorlevel 1 ( echo [ERROR] SDK download failed. & pause & exit /b 1 )

echo.
echo [2/3] Configuring CMake...
if exist build\CMakeCache.txt "%CMAKE%" -E remove_directory build
"%CMAKE%" -S . -B build
if errorlevel 1 ( echo [ERROR] CMake configuration failed. & pause & exit /b 1 )

echo.
echo [3/3] Building...
"%CMAKE%" --build build --config Release
if errorlevel 1 ( echo [ERROR] Build failed. & pause & exit /b 1 )

echo.
echo === Done! ===
echo Run: build\Release\PitWall-ETS2.exe
echo.
pause
