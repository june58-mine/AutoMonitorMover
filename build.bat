@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build

windres src\app.rc -O coff -o build\app.res
if errorlevel 1 exit /b 1

g++ -std=c++17 -O2 -s -Wall -Wextra -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE -municode -mwindows ^
    src\main.cpp src\config.cpp src\monitor.cpp src\window_watcher.cpp src\tray_ui.cpp src\updater.cpp build\app.res ^
    -o build\AutoMonitorMover.exe ^
    -static -static-libgcc -static-libstdc++ ^
    -luser32 -lshell32 -lcomctl32 -ldwmapi -ladvapi32 -lwinhttp

if errorlevel 1 exit /b 1
echo Build succeeded: build\AutoMonitorMover.exe
