@echo off
setlocal
set ROOT=%~dp0
call "D:\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /MD /EHsc /std:c++17 /DGLEW_STATIC /I"%ROOT%sdk\source\lib" /I"%ROOT%sdk\deps\glew-2.1.0\include" "%ROOT%test_ffgl.cpp" /Fo"%ROOT%build\test_ffgl.obj" /Fe"%ROOT%build\test_ffgl.exe" /link /NODEFAULTLIB:LIBCMT "%ROOT%sdk\deps\glew-2.1.0\lib\Release\x64\glew32s.lib" opengl32.lib gdi32.lib user32.lib
if errorlevel 1 exit /b 1
"%ROOT%build\test_ffgl.exe"
