@echo off
setlocal

set OUT_DIR=%~dp0..\thirdparty\webview2

if exist "%OUT_DIR%\include\WebView2.h" (
    echo [WebView2] SDK already present, skipping download.
    exit /b 0
)

echo [WebView2] Fetching latest version from NuGet...

for /f "delims=" %%V in ('powershell -NoProfile -Command ^
    "(Invoke-RestMethod https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/index.json).versions[-1]"') do (
    set VERSION=%%V
)

echo [WebView2] Downloading version %VERSION%...

powershell -NoProfile -Command ^
    "Invoke-WebRequest -Uri 'https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/%VERSION%' -OutFile '%TEMP%\webview2.zip'"

if errorlevel 1 (
    echo [ERROR] Download failed.
    exit /b 1
)

echo [WebView2] Extracting...

powershell -NoProfile -Command ^
    "Expand-Archive -Path '%TEMP%\webview2.zip' -DestinationPath '%TEMP%\webview2_pkg' -Force"

mkdir "%OUT_DIR%\include" 2>nul
mkdir "%OUT_DIR%\lib\x64"  2>nul

xcopy /E /I /Y "%TEMP%\webview2_pkg\build\native\include" "%OUT_DIR%\include" >nul
xcopy /E /I /Y "%TEMP%\webview2_pkg\build\native\x64"    "%OUT_DIR%\lib\x64" >nul

echo [WebView2] Done. SDK at thirdparty\webview2\

endlocal
