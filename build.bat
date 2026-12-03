@echo off
setlocal enabledelayedexpansion

set ROOT=%~dp0
set SDK=%ROOT%sdk
set BUILD=%ROOT%build
set OUT=%ROOT%out
set ARENA_DIR=%USERPROFILE%\Documents\Resolume Arena\Extra Effects

if not exist "%BUILD%" mkdir "%BUILD%"
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%ARENA_DIR%" mkdir "%ARENA_DIR%"

if exist "D:\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" (
    call "D:\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
) else if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
    call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
) else (
    echo ERROR: Visual Studio x64 Build Tools not found.
    exit /b 1
)

set CFLAGS=/nologo /O2 /MT /EHsc /std:c++17 /W3 /DWIN32 /DNDEBUG /D_WINDOWS /D_USRDLL /DGLEW_STATIC /I"%SDK%\source\lib" /I"%SDK%\deps\glew-2.1.0\include" /I"%ROOT%src"
set LIBS="%SDK%\deps\glew-2.1.0\lib\Release\x64\glew32s.lib" opengl32.lib gdi32.lib user32.lib
set DEF="%SDK%\build\windows\FFGLPlugins.def"

echo [1/5] Compiling FFGLSDK.obj...
cl %CFLAGS% /c "%SDK%\source\lib\FFGLSDK.cpp" /Fo"%BUILD%\FFGLSDK.obj" || exit /b 1

for %%P in (KuanfuASCII KuanfuHalftone KuanfuBlobTrack KuanfuGradientMap) do (
    echo [Build] %%P.dll...
    cl %CFLAGS% /c "%ROOT%src\%%P.cpp" /Fo"%BUILD%\%%P.obj"
    if errorlevel 1 exit /b 1
    link /nologo /DLL /OPT:REF /OPT:ICF /DEF:%DEF% /OUT:"%OUT%\%%P.dll" "%BUILD%\FFGLSDK.obj" "%BUILD%\%%P.obj" %LIBS%
    if errorlevel 1 exit /b 1
    copy /Y "%OUT%\%%P.dll" "%ARENA_DIR%\%%P.dll" >nul
    if errorlevel 1 exit /b 1
)

echo.
echo SUCCESS! Installed into:
echo   %ARENA_DIR%
dir /b "%ARENA_DIR%\Kuanfu*.dll"
