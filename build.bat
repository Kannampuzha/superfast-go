@echo off
rem Builds build\SuperFastGo.exe with MinGW-w64 g++ (winget install BrechtSanders.WinLibs.POSIX.UCRT)
setlocal
cd /d "%~dp0"
where g++ >nul 2>nul || set "PATH=%LOCALAPPDATA%\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin;%PATH%"
where g++ >nul 2>nul || (echo g++ not found. Install it with: winget install BrechtSanders.WinLibs.POSIX.UCRT & exit /b 1)
if not exist build mkdir build
powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-icon.ps1 -Out build\app.ico || exit /b 1
windres src\app.rc -O coff -o build\app.res.o || exit /b 1
g++ -std=c++17 -O2 -Wall -municode -mwindows -static -s src\main.cpp build\app.res.o -o build\SuperFastGo.exe ^
    -lgdiplus -lgdi32 -luser32 -ldwmapi -liphlpapi -lwlanapi -lshell32 -lole32 -loleaut32 -luuid -ladvapi32 || exit /b 1
echo.
echo Built build\SuperFastGo.exe
