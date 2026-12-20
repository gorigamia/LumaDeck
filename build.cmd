@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
windres -c 65001 -J rc -O coff src/LumaDeck.rc build/ui.o || exit /b 1
g++ src/main.cpp -std=c++17 -O3 -static -s -municode -mwindows -o build/LumaDeck.exe build/ui.o -lstrmiids -lole32 -loleaut32 -lgdi32 -luuid -ldwmapi -lcomctl32 || exit /b 1
echo build\LumaDeck.exe
