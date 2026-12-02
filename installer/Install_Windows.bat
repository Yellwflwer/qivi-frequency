@echo off
setlocal EnableExtensions

echo ============================================================================
echo   QIVI Frequency - Windows VST3 Installer
echo ============================================================================
echo.

:: Check Administrator privileges
net session >nul 2>&1
if not %errorlevel%==0 (
    echo Administrator privileges are required. Launching elevated installer...
    powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

set "SRC_BUNDLE=%~dp0Windows\QIVI Frequency.vst3"
set "VST3_DIR=C:\Program Files\Common Files\VST3"
set "DST_BUNDLE=%VST3_DIR%\QIVI Frequency.vst3"

if not exist "%SRC_BUNDLE%" (
    echo [ERROR] Source plugin bundle not found:
    echo   "%SRC_BUNDLE%"
    echo.
    echo Please extract the full zip archive before running this installer.
    pause
    exit /b 1
)

if not exist "%VST3_DIR%" (
    echo Creating VST3 directory: "%VST3_DIR%"
    mkdir "%VST3_DIR%"
    if errorlevel 1 (
        echo [ERROR] Failed to create directory "%VST3_DIR%".
        pause
        exit /b 1
    )
)

echo Removing previous version if present...
if exist "%DST_BUNDLE%\" (
    rmdir /s /q "%DST_BUNDLE%"
)
if exist "%DST_BUNDLE%" (
    del /f /q "%DST_BUNDLE%"
)

echo Installing QIVI Frequency.vst3...
xcopy /E /I /Y "%SRC_BUNDLE%" "%DST_BUNDLE%"
if errorlevel 1 (
    echo.
    echo [ERROR] Installation failed while copying files to "%DST_BUNDLE%".
    pause
    exit /b 1
)

echo.
echo ============================================================================
echo   SUCCESS: QIVI Frequency.vst3 installed cleanly!
echo   Location: "%DST_BUNDLE%"
echo.
echo   Please open your DAW (FL Studio, Ableton, Reaper, Cubase, Studio One)
echo   and run Rescan Plugins.
echo ============================================================================
echo.
pause
exit /b 0
