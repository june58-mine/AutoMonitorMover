#pragma once

#include "config.h"
#include "updater.h"
#include "window_watcher.h"

#include <windows.h>
#include <shellapi.h>
#include <vector>

class TrayUI {
public:
    TrayUI(HINSTANCE hInstance, WindowWatcher& watcher);
    ~TrayUI();

    bool Initialize(const AppConfig& initialConfig);
    void Shutdown();
    void OpenSettingsWindow();

private:
    static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void AddTrayIcon();
    void RemoveTrayIcon();
    void UpdateTrayTooltip();
    void ShowContextMenu();

    void CreateSettingsControls(HWND hwnd);
    void PopulateSettingsControls();
    void RefreshRunningAppsList();
    void ApplySettingsFromUI();
    void AddTextItemToList(HWND hEdit, HWND hList);
    void RemoveSelectedFromList(HWND hList);
    void MoveListItem(HWND hList, int delta);

    HINSTANCE hInstance_ = nullptr;
    WindowWatcher& watcher_;
    UpdaterDialog updateWindow_;
    AppConfig config_;

    HWND trayHwnd_ = nullptr;
    HWND settingsHwnd_ = nullptr;
    NOTIFYICONDATAW nid_{};
    HFONT uiFont_ = nullptr;

    // Settings window controls
    HWND hListRunning_ = nullptr;
    HWND hListMoveApps_ = nullptr;
    HWND hEditMoveApp_ = nullptr;
    HWND hListTriggers_ = nullptr;
    HWND hEditTrigger_ = nullptr;
    HWND hComboMonitor_ = nullptr;
    HWND hCheckSingleSecondary_ = nullptr;
    HWND hCheckAutoStart_ = nullptr;

    std::vector<RunningAppInfo> runningAppsCache_;
    std::vector<std::wstring> monitorDevicesCache_;
};
