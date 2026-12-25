@echo off
setlocal
if defined VSCMD_VER goto build
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio with C++ is needed & exit /b 1
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio with C++ is needed & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
:build
cd /d "%~dp0"
if not exist build\out\build.ninja cmake -G Ninja -S . -B build\out -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake --build build\out || exit /b 1
echo BUILD OK
