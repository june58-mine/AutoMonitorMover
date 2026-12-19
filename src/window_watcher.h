#pragma once

#include "config.h"

#include <windows.h>
#include <string>
#include <vector>

struct RunningAppInfo {
    HWND hwnd = nullptr;
    std::wstring processName;
    std::wstring windowTitle;
};

class WindowWatcher {
public:
    WindowWatcher() = default;
    ~WindowWatcher();

    bool Start();
    void Stop();

    void SetConfig(const AppConfig& config);
    const AppConfig& GetConfig() const { return config_; }

    static std::vector<RunningAppInfo> GetRunningAppWindows();
    static std::wstring GetProcessNameFromHwnd(HWND hwnd);
    static std::wstring GetWindowTitleText(HWND hwnd);
    static bool IsEligibleAppWindow(HWND hwnd);

private:
    static void CALLBACK WinEventProc(HWINEVENTHOOK hWinEventHook, DWORD event, HWND hwnd,
                                      LONG idObject, LONG idChild, DWORD dwEventThread,
                                      DWORD dwmsEventTime);
    void HandleTriggerWindow(HWND triggerHwnd);

    AppConfig config_;
    HWINEVENTHOOK hookForeground_ = nullptr;
    HWINEVENTHOOK hookShow_ = nullptr;
    HWINEVENTHOOK hookLocation_ = nullptr;
    HWND lastTriggerHwnd_ = nullptr;
    ULONGLONG lastTriggerTick_ = 0;
    HWND lastZoomedHwnd_ = nullptr;

    static WindowWatcher* instance_;
};
