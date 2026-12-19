#include "config.h"
#include "tray_ui.h"
#include "window_watcher.h"

#include <commctrl.h>
#include <windows.h>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\AutoMonitorMover_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        MessageBoxW(nullptr,
                    L"AutoMonitorMover가 이미 실행 중입니다.\n시스템 트레이 아이콘을 확인해 주세요.",
                    L"AutoMonitorMover", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    AppConfig config = LoadConfig();

    WindowWatcher watcher;
    TrayUI tray(hInstance, watcher);
    if (!tray.Initialize(config)) {
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    watcher.Start();

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    watcher.Stop();
    tray.Shutdown();
    if (hMutex) CloseHandle(hMutex);
    return static_cast<int>(msg.wParam);
}
