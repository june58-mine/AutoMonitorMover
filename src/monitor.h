#pragma once

#include <windows.h>
#include <string>
#include <vector>

struct MonitorInfoItem {
    HMONITOR handle = nullptr;
    RECT rcMonitor{};
    RECT rcWork{};
    bool isPrimary = false;
    std::wstring deviceName;
};

std::vector<MonitorInfoItem> GetAllMonitors();
HMONITOR GetPrimaryMonitor();
HMONITOR GetTargetSecondaryMonitor(const std::wstring& preferredDevice);
bool IsWindowOnMonitor(HWND hwnd, HMONITOR monitor);
bool IsWindowMaximizedOrFullscreen(HWND hwnd);
bool MoveWindowToMonitorAndMaximize(HWND hwnd, HMONITOR targetMonitor);
