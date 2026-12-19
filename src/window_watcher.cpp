#include "window_watcher.h"
#include "monitor.h"

#include <dwmapi.h>
#include <unordered_set>

namespace {

bool IsSystemShellClass(const std::wstring& cls) {
    static const std::unordered_set<std::wstring> kIgnoredClasses = {
        L"Shell_TrayWnd",
        L"Shell_SecondaryTrayWnd",
        L"Progman",
        L"WorkerW",
        L"Windows.UI.Core.CoreWindow",
        L"TaskListThumbnailWnd",
        L"MultitaskingViewFrame",
        L"ForegroundStaging",
        L"ApplicationManager_DesktopShellWindow",
        L"NotifyIconOverflowWindow",
        L"TopLevelWindowForOverflowXamlIsland",
        L"Xaml_WindowedPopupClass",
        L"AutoMonitorMoverTrayClass",
        L"AutoMonitorMoverSettingsClass",
        L"AutoMonitorMoverUpdateClass"
    };
    return kIgnoredClasses.find(cls) != kIgnoredClasses.end();
}

} // namespace

WindowWatcher* WindowWatcher::instance_ = nullptr;

WindowWatcher::~WindowWatcher() {
    Stop();
}

bool WindowWatcher::Start() {
    if (hookForeground_ || hookShow_) return true;
    instance_ = this;

    hookForeground_ = SetWinEventHook(
        EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, WinEventProc, 0, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    hookShow_ = SetWinEventHook(
        EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW,
        nullptr, WinEventProc, 0, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    return hookForeground_ != nullptr;
}

void WindowWatcher::Stop() {
    if (hookForeground_) {
        UnhookWinEvent(hookForeground_);
        hookForeground_ = nullptr;
    }
    if (hookShow_) {
        UnhookWinEvent(hookShow_);
        hookShow_ = nullptr;
    }
    if (instance_ == this) {
        instance_ = nullptr;
    }
}

void WindowWatcher::SetConfig(const AppConfig& config) {
    config_ = config;
}

std::wstring WindowWatcher::GetProcessNameFromHwnd(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return {};

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return {};

    wchar_t pathBuf[MAX_PATH * 2] = {};
    DWORD size = static_cast<DWORD>(std::size(pathBuf));
    std::wstring name;
    if (QueryFullProcessImageNameW(hProc, 0, pathBuf, &size)) {
        std::wstring full(pathBuf, size);
        size_t pos = full.find_last_of(L"\\/");
        name = (pos == std::wstring::npos) ? full : full.substr(pos + 1);
    }
    CloseHandle(hProc);
    return name;
}

std::wstring WindowWatcher::GetWindowTitleText(HWND hwnd) {
    int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return {};
    std::wstring title(len + 1, L'\0');
    int copied = GetWindowTextW(hwnd, title.data(), len + 1);
    title.resize(copied > 0 ? copied : 0);
    return title;
}

bool WindowWatcher::IsEligibleAppWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd)) {
        return false;
    }
    if (GetAncestor(hwnd, GA_ROOT) != hwnd) {
        return false;
    }

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) {
        return false;
    }
    if (exStyle & WS_EX_NOACTIVATE) {
        return false;
    }

    // Filter out UWP suspended / virtual-desktop-hidden windows
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) {
        return false;
    }

    wchar_t clsBuf[128] = {};
    if (GetClassNameW(hwnd, clsBuf, static_cast<int>(std::size(clsBuf))) > 0) {
        if (IsSystemShellClass(clsBuf)) return false;
    }

    RECT rc{};
    if (!GetWindowRect(hwnd, &rc)) return false;
    if ((rc.right - rc.left) < 120 || (rc.bottom - rc.top) < 80) {
        return false;
    }

    if (GetWindowTextLengthW(hwnd) <= 0) {
        return false;
    }

    return true;
}

std::vector<RunningAppInfo> WindowWatcher::GetRunningAppWindows() {
    struct EnumCtx {
        std::vector<RunningAppInfo> items;
        DWORD selfPid = GetCurrentProcessId();
    } ctx;

    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* c = reinterpret_cast<EnumCtx*>(lParam);
        if (!IsEligibleAppWindow(hwnd)) return TRUE;

        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == c->selfPid) return TRUE;

        std::wstring proc = GetProcessNameFromHwnd(hwnd);
        std::wstring title = GetWindowTitleText(hwnd);
        if (!proc.empty()) {
            c->items.push_back({hwnd, std::move(proc), std::move(title)});
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    return ctx.items;
}

void CALLBACK WindowWatcher::WinEventProc(HWINEVENTHOOK, DWORD event, HWND hwnd,
                                          LONG idObject, LONG idChild, DWORD, DWORD) {
    if (!instance_) return;
    if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !hwnd) return;
    if (event != EVENT_SYSTEM_FOREGROUND && event != EVENT_OBJECT_SHOW) return;

    instance_->HandleTriggerWindow(hwnd);
}

void WindowWatcher::HandleTriggerWindow(HWND triggerHwnd) {
    if (!config_.enabled || config_.moveApps.empty()) return;

    if (!IsEligibleAppWindow(triggerHwnd)) return;

    // Debounce rapid duplicate events for the same window
    ULONGLONG now = GetTickCount64();
    if (triggerHwnd == lastTriggerHwnd_ && (now - lastTriggerTick_) < 300) {
        return;
    }
    lastTriggerHwnd_ = triggerHwnd;
    lastTriggerTick_ = now;

    HMONITOR primaryMon = GetPrimaryMonitor();
    HMONITOR targetMon = GetTargetSecondaryMonitor(config_.targetMonitorDevice);
    if (!primaryMon || !targetMon || primaryMon == targetMon) {
        return;
    }

    // Trigger only when the newly activated/shown app is on the Primary monitor
    if (!IsWindowOnMonitor(triggerHwnd, primaryMon)) {
        return;
    }

    std::wstring triggerProc = GetProcessNameFromHwnd(triggerHwnd);
    std::wstring triggerTitle = GetWindowTitleText(triggerHwnd);
    if (triggerProc.empty()) return;

    // If user configured trigger filters, verify the new app matches one of them
    if (!config_.triggerFilters.empty()) {
        if (!MatchesRuleList(triggerProc, triggerTitle, config_.triggerFilters)) {
            return;
        }
    }

    std::wstring triggerProcLower = ToLower(triggerProc);

    struct MoveCtx {
        HMONITOR primaryMon;
        HMONITOR targetMon;
        HWND triggerHwnd;
        std::wstring triggerProcLower;
        const std::vector<std::wstring>* moveApps;
    } ctx{primaryMon, targetMon, triggerHwnd, triggerProcLower, &config_.moveApps};

    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* c = reinterpret_cast<MoveCtx*>(lParam);
        if (hwnd == c->triggerHwnd) return TRUE;
        if (!IsEligibleAppWindow(hwnd)) return TRUE;
        if (!IsWindowOnMonitor(hwnd, c->primaryMon)) return TRUE;

        std::wstring proc = GetProcessNameFromHwnd(hwnd);
        if (proc.empty()) return TRUE;

        // Don't move another window belonging to the exact same process the user just focused
        if (ToLower(proc) == c->triggerProcLower) return TRUE;

        std::wstring title = GetWindowTitleText(hwnd);
        if (MatchesRuleList(proc, title, *c->moveApps)) {
            MoveWindowToMonitorAndMaximize(hwnd, c->targetMon);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
}
