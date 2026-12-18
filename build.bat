@echo off
rem Builds build\SuperFastGo.exe with MinGW-w64 g++.
rem   Local:  winget install BrechtSanders.WinLibs.POSIX.UCRT   then   build.bat
rem   CI:     .github\workflows\release.yml (MSYS2 UCRT64 toolchain on a GitHub-hosted runner)
rem Version: set SFG_VERSION=1.2.3 before running (default 1.0.0). FileVersion and ProductVersion always match.
setlocal
cd /d "%~dp0"
where g++ >nul 2>nul || set "PATH=%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin;%PATH%"
where g++ >nul 2>nul || (echo g++ not found. Install it with: winget install BrechtSanders.WinLibs.POSIX.UCRT & exit /b 1)
if not exist build mkdir build

if "%SFG_VERSION%"=="" set "SFG_VERSION=1.0.0"
set "SFG_VERSION=%SFG_VERSION:v=%"
set "VMAJ=0" & set "VMIN=0" & set "VPAT=0"
for /f "tokens=1-3 delims=." %%a in ("%SFG_VERSION%") do (set "VMAJ=%%a" & set "VMIN=%%b" & set "VPAT=%%c")
if "%VMIN%"=="" set "VMIN=0"
if "%VPAT%"=="" set "VPAT=0"
> build\version.h echo #define VER_STR "%VMAJ%.%VMIN%.%VPAT%"
>> build\version.h echo #define VER_NUM %VMAJ%,%VMIN%,%VPAT%,0
echo Version %VMAJ%.%VMIN%.%VPAT%

powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-icon.ps1 -Out build\app.ico || exit /b 1
windres --include-dir build src\app.rc -O coff -o build\app.res.o || exit /b 1
g++ -std=c++17 -O2 -Wall -municode -mwindows -static -s src\main.cpp build\app.res.o -o build\SuperFastGo.exe ^
    -lgdiplus -lgdi32 -luser32 -ldwmapi -liphlpapi -lwlanapi -lshell32 -lole32 -loleaut32 -luuid -ladvapi32 || exit /b 1
echo.
echo Built build\SuperFastGo.exe
