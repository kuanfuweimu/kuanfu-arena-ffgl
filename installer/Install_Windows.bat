@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

set "SCRIPT_DIR=%~dp0"
set "ARENA_DIR=%USERPROFILE%\Documents\Resolume Arena\Extra Effects"
set "AVENUE_BASE=%USERPROFILE%\Documents\Resolume Avenue"
set "AVENUE_DIR=%AVENUE_BASE%\Extra Effects"

echo ==================================================
echo   Kuanfu FFGL Effects - Windows Installer (x64)
echo   Resolume Arena / Avenue
echo ==================================================
echo.

tasklist /FI "IMAGENAME eq Arena.exe" 2>nul | find /I "Arena.exe" >nul
if %errorlevel%==0 (
    echo [WARNING] Resolume Arena is currently running!
    echo Please close Resolume Arena first to avoid locked DLL files, then press any key.
    echo [提示] 检测到 Resolume Arena 正在运行，请先关闭 Arena 再按任意键继续。
    pause
)

if not exist "%SCRIPT_DIR%Kuanfu*.dll" (
    echo [ERROR] No Kuanfu*.dll files found next to this installer.
    echo Please extract the ZIP archive first before running Install_Windows.bat.
    pause
    exit /b 1
)

if not exist "%ARENA_DIR%" mkdir "%ARENA_DIR%"
for %%F in ("%SCRIPT_DIR%Kuanfu*.dll") do (
    echo   -^> Installing %%~nxF to "%ARENA_DIR%"
    copy /Y "%%F" "%ARENA_DIR%\%%~nxF" >nul
    if errorlevel 1 (
        echo [ERROR] Failed to copy %%~nxF. Make sure Resolume Arena is closed.
        pause
        exit /b 1
    )
)

if exist "%AVENUE_BASE%" (
    echo.
    echo Detected Resolume Avenue - installing there as well...
    if not exist "%AVENUE_DIR%" mkdir "%AVENUE_DIR%"
    for %%F in ("%SCRIPT_DIR%Kuanfu*.dll") do (
        echo   -^> Installing %%~nxF to "%AVENUE_DIR%"
        copy /Y "%%F" "%AVENUE_DIR%\%%~nxF" >nul
    )
)

echo.
echo ==================================================
echo   SUCCESS! 安装完成！
echo ==================================================
echo.
echo Next step (下一步):
echo   1. Open / Restart Resolume Arena (打开或重启 Resolume Arena)
echo   2. Search 'KF' in the Effects panel (在右侧 Effects 栏搜索 'KF'):
echo      - KF ASCII Matrix
echo      - KF Halftone
echo      - KF Blob Track
echo      - KF Gradient Map
echo.
pause
