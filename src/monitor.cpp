#include "monitor.h"

#include <algorithm>

namespace {

BOOL CALLBACK EnumMonitorsProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam) {
    auto* list = reinterpret_cast<std::vector<MonitorInfoItem>*>(lParam);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMonitor, &mi)) {
        MonitorInfoItem item;
        item.handle = hMonitor;
        item.rcMonitor = mi.rcMonitor;
        item.rcWork = mi.rcWork;
        item.isPrimary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
        item.deviceName = mi.szDevice;
        list->push_back(std::move(item));
    }
    return TRUE;
}

} // namespace

std::vector<MonitorInfoItem> GetAllMonitors() {
    std::vector<MonitorInfoItem> monitors;
    EnumDisplayMonitors(nullptr, nullptr, EnumMonitorsProc, reinterpret_cast<LPARAM>(&monitors));
    return monitors;
}

HMONITOR GetPrimaryMonitor() {
    for (const auto& m : GetAllMonitors()) {
        if (m.isPrimary) return m.handle;
    }
    return nullptr;
}

HMONITOR GetTargetSecondaryMonitor(const std::wstring& preferredDevice) {
    auto monitors = GetAllMonitors();
    HMONITOR firstSecondary = nullptr;

    for (const auto& m : monitors) {
        if (m.isPrimary) continue;
        if (!firstSecondary) firstSecondary = m.handle;
        if (!preferredDevice.empty() && m.deviceName == preferredDevice) {
            return m.handle;
        }
    }
    return firstSecondary;
}

bool IsWindowOnMonitor(HWND hwnd, HMONITOR monitor) {
    if (!hwnd || !monitor) return false;
    return MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) == monitor;
}

bool IsWindowMaximizedOrFullscreen(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd) || IsIconic(hwnd)) return false;
    if (IsZoomed(hwnd)) return true;

    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL);
    if (!mon) return false;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return false;

    RECT rc{};
    if (!GetWindowRect(hwnd, &rc)) return false;
    return rc.left <= mi.rcMonitor.left && rc.top <= mi.rcMonitor.top &&
           rc.right >= mi.rcMonitor.right && rc.bottom >= mi.rcMonitor.bottom;
}

bool MoveWindowToMonitorAndMaximize(HWND hwnd, HMONITOR targetMonitor) {
    if (!IsWindow(hwnd) || !targetMonitor || IsIconic(hwnd)) {
        return false;
    }

    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(targetMonitor, &mi)) {
        return false;
    }

    const RECT& work = mi.rcWork;
    const int workW = work.right - work.left;
    const int workH = work.bottom - work.top;
    const int normW = std::min(1100, std::max(400, workW - 80));
    const int normH = std::min(750, std::max(300, workH - 80));
    const int normX = work.left + (workW - normW) / 2;
    const int normY = work.top + (workH - normH) / 2;

    if (IsZoomed(hwnd)) {
        // Restore without activating so we can move cleanly across monitors/DPIs
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }

    SetWindowPos(hwnd, nullptr, normX, normY, normW, normH,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);

    // Use SetWindowPlacement with SW_SHOWMAXIMIZED so it maximizes on target monitor
    // without stealing foreground focus from the newly activated app.
    WINDOWPLACEMENT wp{};
    wp.length = sizeof(wp);
    if (GetWindowPlacement(hwnd, &wp)) {
        wp.showCmd = SW_SHOWMAXIMIZED;
        wp.rcNormalPosition = {normX, normY, normX + normW, normY + normH};
        SetWindowPlacement(hwnd, &wp);
    } else {
        ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    }

    return true;
}
