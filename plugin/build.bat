@echo off
rem Builds ItemXL.dll (the TW3SE plugin) and itemxl-cli.exe (the same core for tests) with Zig's C++ compiler.
rem   python -m pip install --user ziglang      (once)
rem   build.bat         both
rem   build.bat cli     only itemxl-cli.exe (needs no TW3SE SDK; without the SDK this happens anyway)
setlocal
cd /d "%~dp0"
set "SDK=..\third_party\TW3SE-SDK\include"
rem the core: every src\*.cpp but the two programs' own (plugin.cpp, cli.cpp)
set "SRC="
for %%f in (src\*.cpp) do if /i not "%%~nf"=="plugin" if /i not "%%~nf"=="cli" call set "SRC=%%SRC%% %%f"
set "FLAGS=-std=c++17 -O2 -target x86_64-windows-gnu -Isrc -I%SDK% -Wall -static"
if not exist out mkdir out

if not defined ZIG_GLOBAL_CACHE_DIR set "ZIG_GLOBAL_CACHE_DIR=%CD%\.zig-cache"
if not defined ZIG_LOCAL_CACHE_DIR set "ZIG_LOCAL_CACHE_DIR=%CD%\.zig-cache"

set "PY=python"
if exist "%USERPROFILE%\.local\bin\python3.14.exe" set "PY=%USERPROFILE%\.local\bin\python3.14.exe"
if exist "%APPDATA%\Python\Python314\site-packages\ziglang\zig.exe" (
    set "ZIG=%APPDATA%\Python\Python314\site-packages\ziglang\zig.exe"
) else (
    set "ZIG=%PY% -m ziglang"
)

set "DLL=1"
if /i "%~1"=="cli" set "DLL="
if defined DLL if not exist "%SDK%\tw3se\tw3se.h" (
    echo no TW3SE SDK in third_party\TW3SE-SDK: building only itemxl-cli.exe
    set "DLL="
)
if defined DLL (
    echo building ItemXL.dll
    %ZIG% c++ %FLAGS% -shared -o out\ItemXL.dll %SRC% src\plugin.cpp src\version.rc -lshell32 -lole32 || exit /b 1
)

echo building itemxl-cli.exe
%ZIG% c++ %FLAGS% -o out\itemxl-cli.exe %SRC% src\cli.cpp src\version.rc -ladvapi32 -lshell32 -lole32 || exit /b 1

if defined DLL (echo done: out\ItemXL.dll, out\itemxl-cli.exe) else (echo done: out\itemxl-cli.exe)
