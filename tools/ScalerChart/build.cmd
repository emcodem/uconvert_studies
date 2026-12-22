@echo off
rem Windows build: CMake + Ninja with the Visual Studio x64 tools, at idle priority, one reused build folder.
rem Usage: build.cmd [vcvars64.bat path]
setlocal
set VCVARS=%~1
if "%VCVARS%"=="" set VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat
call "%VCVARS%" >nul || exit /b 1
cd /d "%~dp0"
if not exist build\build.ninja start "" /b /wait /low cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release || exit /b 1
start "" /b /wait /low cmake --build build || exit /b 1
