@echo off
chcp 65001 >nul
setlocal

set "ARENA_DIR=%USERPROFILE%\Documents\Resolume Arena\Extra Effects"
set "AVENUE_DIR=%USERPROFILE%\Documents\Resolume Avenue\Extra Effects"

echo ==================================================
echo   Kuanfu FFGL Effects - Windows Uninstaller
echo ==================================================
echo.

for %%P in (KuanfuASCII.dll KuanfuHalftone.dll KuanfuBlobTrack.dll KuanfuGradientMap.dll) do (
    if exist "%ARENA_DIR%\%%P" (
        echo   -^> Removing "%ARENA_DIR%\%%P"
        del /F /Q "%ARENA_DIR%\%%P"
    )
    if exist "%AVENUE_DIR%\%%P" (
        echo   -^> Removing "%AVENUE_DIR%\%%P"
        del /F /Q "%AVENUE_DIR%\%%P"
    )
)

echo.
echo Done! 已卸载完成。重启 Resolume Arena 后生效。
pause
