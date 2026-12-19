#include "tray_ui.h"
#include "monitor.h"
#include "resource.h"

#include <commctrl.h>
#include <unordered_set>

namespace {

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT ID_TRAY_ICON = 1001;

constexpr UINT IDM_TOGGLE_ENABLE = 2001;
constexpr UINT IDM_OPEN_SETTINGS = 2002;
constexpr UINT IDM_TOGGLE_AUTOSTART = 2003;
constexpr UINT IDM_CHECK_UPDATE = 2004;
constexpr UINT IDM_EXIT = 2005;

constexpr int IDC_LIST_RUNNING = 3001;
constexpr int IDC_BTN_REFRESH = 3002;
constexpr int IDC_BTN_ADD_FROM_RUNNING_MOVE = 3003;
constexpr int IDC_BTN_ADD_FROM_RUNNING_TRIG = 3004;
constexpr int IDC_LIST_MOVE = 3005;
constexpr int IDC_EDIT_MOVE = 3006;
constexpr int IDC_BTN_ADD_MOVE = 3007;
constexpr int IDC_BTN_DEL_MOVE = 3008;
constexpr int IDC_LIST_TRIG = 3009;
constexpr int IDC_EDIT_TRIG = 3010;
constexpr int IDC_BTN_ADD_TRIG = 3011;
constexpr int IDC_BTN_DEL_TRIG = 3012;
constexpr int IDC_COMBO_MONITOR = 3013;
constexpr int IDC_CHECK_AUTOSTART = 3014;
constexpr int IDC_BTN_SAVE = 3015;
constexpr int IDC_BTN_CLOSE = 3016;
constexpr int IDC_BTN_UPDATE = 3017;
constexpr int IDC_BTN_MOVE_UP = 3018;
constexpr int IDC_BTN_MOVE_DOWN = 3019;
constexpr int IDC_CHECK_SINGLE_SECONDARY = 3020;

constexpr wchar_t kTrayClassName[] = L"AutoMonitorMoverTrayClass";
constexpr wchar_t kSettingsClassName[] = L"AutoMonitorMoverSettingsClass";

std::vector<std::wstring> ReadListBoxItems(HWND hList) {
    std::vector<std::wstring> items;
    int count = static_cast<int>(SendMessageW(hList, LB_GETCOUNT, 0, 0));
    for (int i = 0; i < count; ++i) {
        int len = static_cast<int>(SendMessageW(hList, LB_GETTEXTLEN, i, 0));
        if (len > 0) {
            std::wstring text(len + 1, L'\0');
            SendMessageW(hList, LB_GETTEXT, i, reinterpret_cast<LPARAM>(text.data()));
            text.resize(len);
            items.push_back(std::move(text));
        }
    }
    return items;
}

bool ListBoxContainsInsensitive(HWND hList, const std::wstring& value) {
    std::wstring target = ToLower(Trim(value));
    for (const auto& item : ReadListBoxItems(hList)) {
        if (ToLower(Trim(item)) == target) return true;
    }
    return false;
}

} // namespace

TrayUI::TrayUI(HINSTANCE hInstance, WindowWatcher& watcher)
    : hInstance_(hInstance), watcher_(watcher), updateWindow_(hInstance) {}

TrayUI::~TrayUI() {
    Shutdown();
}

bool TrayUI::Initialize(const AppConfig& initialConfig) {
    config_ = initialConfig;
    watcher_.SetConfig(config_);

    uiFont_ = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Malgun Gothic");

    WNDCLASSEXW trayWc{};
    trayWc.cbSize = sizeof(trayWc);
    trayWc.lpfnWndProc = TrayWndProc;
    trayWc.hInstance = hInstance_;
    trayWc.lpszClassName = kTrayClassName;
    RegisterClassExW(&trayWc);

    WNDCLASSEXW setWc{};
    setWc.cbSize = sizeof(setWc);
    setWc.lpfnWndProc = SettingsWndProc;
    setWc.hInstance = hInstance_;
    setWc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    setWc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    setWc.lpszClassName = kSettingsClassName;
    setWc.hIcon = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    setWc.hIconSm = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    RegisterClassExW(&setWc);

    trayHwnd_ = CreateWindowExW(0, kTrayClassName, L"AutoMonitorMoverTray", 0,
                                0, 0, 0, 0, nullptr, nullptr, hInstance_, this);
    if (!trayHwnd_) return false;

    AddTrayIcon();
    return true;
}

void TrayUI::Shutdown() {
    updateWindow_.Close();
    if (settingsHwnd_) {
        DestroyWindow(settingsHwnd_);
        settingsHwnd_ = nullptr;
    }
    RemoveTrayIcon();
    if (trayHwnd_) {
        DestroyWindow(trayHwnd_);
        trayHwnd_ = nullptr;
    }
    if (uiFont_) {
        DeleteObject(uiFont_);
        uiFont_ = nullptr;
    }
}

void TrayUI::AddTrayIcon() {
    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = trayHwnd_;
    nid_.uID = ID_TRAY_ICON;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = WM_TRAYICON;
    nid_.hIcon = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    Shell_NotifyIconW(NIM_ADD, &nid_);
    UpdateTrayTooltip();
}

void TrayUI::RemoveTrayIcon() {
    if (nid_.hWnd) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        nid_.hWnd = nullptr;
    }
}

void TrayUI::UpdateTrayTooltip() {
    const wchar_t* status = config_.enabled ? L"활성화됨" : L"일시정지됨";
    wsprintfW(nid_.szTip, L"AutoMonitorMover (%s)", status);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayUI::ShowContextMenu() {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    AppendMenuW(hMenu, MF_STRING, IDM_TOGGLE_ENABLE,
                config_.enabled ? L"일시정지" : L"다시 시작");
    AppendMenuW(hMenu, MF_STRING, IDM_OPEN_SETTINGS, L"설정 열기...");
    AppendMenuW(hMenu, MF_STRING | (config_.startWithWindows ? MF_CHECKED : MF_UNCHECKED),
                IDM_TOGGLE_AUTOSTART, L"Windows 시작 시 자동 실행");
    AppendMenuW(hMenu, MF_STRING, IDM_CHECK_UPDATE, L"업데이트 확인...");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_EXIT, L"종료");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(trayHwnd_);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, trayHwnd_, nullptr);
    PostMessageW(trayHwnd_, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}

void TrayUI::OpenSettingsWindow() {
    if (settingsHwnd_ && IsWindow(settingsHwnd_)) {
        ShowWindow(settingsHwnd_, SW_RESTORE);
        SetForegroundWindow(settingsHwnd_);
        RefreshRunningAppsList();
        return;
    }

    constexpr int winW = 760;
    constexpr int winH = 570;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    settingsHwnd_ = CreateWindowExW(
        0, kSettingsClassName, L"AutoMonitorMover 설정",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        sx, sy, winW, winH,
        nullptr, nullptr, hInstance_, this);

    if (settingsHwnd_) {
        ShowWindow(settingsHwnd_, SW_SHOW);
        UpdateWindow(settingsHwnd_);
    }
}

void TrayUI::CreateSettingsControls(HWND hwnd) {
    auto MakeCtrl = [&](const wchar_t* cls, const wchar_t* text, DWORD style,
                        int x, int y, int w, int h, int id, DWORD exStyle = 0) -> HWND {
        HWND ctrl = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                                    x, y, w, h, hwnd,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                    hInstance_, nullptr);
        if (uiFont_) {
            SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
        }
        return ctrl;
    };

    // Left column: Running apps
    MakeCtrl(L"STATIC", L"현재 실행 중인 앱 (선택 후 오른쪽에 추가)", 0, 16, 14, 330, 20, 0);
    hListRunning_ = MakeCtrl(L"LISTBOX", L"",
                             WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                             16, 38, 330, 360, IDC_LIST_RUNNING);
    MakeCtrl(L"BUTTON", L"새로고침", 0, 16, 406, 95, 28, IDC_BTN_REFRESH);
    MakeCtrl(L"BUTTON", L"이동 앱 추가 >>", 0, 117, 406, 112, 28, IDC_BTN_ADD_FROM_RUNNING_MOVE);
    MakeCtrl(L"BUTTON", L"트리거 추가 >>", 0, 235, 406, 111, 28, IDC_BTN_ADD_FROM_RUNNING_TRIG);

    // Right column top: Move apps (ordered by priority)
    MakeCtrl(L"STATIC", L"이동할 앱 목록 (위쪽 = 메인 모니터 유지 우선순위 높음)", 0, 366, 14, 365, 20, 0);
    hListMoveApps_ = MakeCtrl(L"LISTBOX", L"",
                              WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                              366, 38, 305, 115, IDC_LIST_MOVE);
    MakeCtrl(L"BUTTON", L"▲", 0, 677, 38, 54, 54, IDC_BTN_MOVE_UP);
    MakeCtrl(L"BUTTON", L"▼", 0, 677, 99, 54, 54, IDC_BTN_MOVE_DOWN);
    hEditMoveApp_ = MakeCtrl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 366, 159, 225, 26, IDC_EDIT_MOVE);
    MakeCtrl(L"BUTTON", L"추가", 0, 597, 159, 64, 26, IDC_BTN_ADD_MOVE);
    MakeCtrl(L"BUTTON", L"삭제", 0, 667, 159, 64, 26, IDC_BTN_DEL_MOVE);

    // Right column middle: Trigger filters
    MakeCtrl(L"STATIC", L"트리거 앱 필터 (비워두면 메인 모니터의 모든 다른 앱)", 0, 366, 198, 365, 20, 0);
    hListTriggers_ = MakeCtrl(L"LISTBOX", L"",
                              WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                              366, 222, 365, 100, IDC_LIST_TRIG);
    hEditTrigger_ = MakeCtrl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 366, 328, 225, 26, IDC_EDIT_TRIG);
    MakeCtrl(L"BUTTON", L"추가", 0, 597, 328, 64, 26, IDC_BTN_ADD_TRIG);
    MakeCtrl(L"BUTTON", L"삭제", 0, 667, 328, 64, 26, IDC_BTN_DEL_TRIG);

    // Target monitor, single-occupancy & autostart
    MakeCtrl(L"STATIC", L"대상 보조 모니터", 0, 366, 366, 120, 20, 0);
    hComboMonitor_ = MakeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL,
                              366, 390, 365, 120, IDC_COMBO_MONITOR);
    hCheckSingleSecondary_ = MakeCtrl(L"BUTTON", L"보조 모니터에 최대화/전체화면 앱이 있으면 이동 안 함 (1개씩)",
                                      BS_AUTOCHECKBOX, 366, 422, 375, 24, IDC_CHECK_SINGLE_SECONDARY);
    hCheckAutoStart_ = MakeCtrl(L"BUTTON", L"Windows 시작 시 자동 실행", BS_AUTOCHECKBOX,
                                366, 448, 260, 24, IDC_CHECK_AUTOSTART);

    // Bottom buttons
    MakeCtrl(L"BUTTON", L"업데이트 확인", 0, 366, 484, 115, 32, IDC_BTN_UPDATE);
    MakeCtrl(L"BUTTON", L"저장 및 적용", BS_DEFPUSHBUTTON, 535, 484, 105, 32, IDC_BTN_SAVE);
    MakeCtrl(L"BUTTON", L"닫기", 0, 646, 484, 85, 32, IDC_BTN_CLOSE);
}

void TrayUI::PopulateSettingsControls() {
    SendMessageW(hListMoveApps_, LB_RESETCONTENT, 0, 0);
    for (const auto& app : config_.moveApps) {
        SendMessageW(hListMoveApps_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(app.c_str()));
    }

    SendMessageW(hListTriggers_, LB_RESETCONTENT, 0, 0);
    for (const auto& trig : config_.triggerFilters) {
        SendMessageW(hListTriggers_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(trig.c_str()));
    }

    SendMessageW(hComboMonitor_, CB_RESETCONTENT, 0, 0);
    monitorDevicesCache_.clear();
    SendMessageW(hComboMonitor_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"자동 (첫 번째 보조 모니터)"));
    monitorDevicesCache_.push_back(L"");

    int selectedIdx = 0;
    for (const auto& m : GetAllMonitors()) {
        if (m.isPrimary) continue;
        wchar_t label[160] = {};
        wsprintfW(label, L"%s (%ldx%ld)", m.deviceName.c_str(),
                  m.rcMonitor.right - m.rcMonitor.left,
                  m.rcMonitor.bottom - m.rcMonitor.top);
        int idx = static_cast<int>(SendMessageW(hComboMonitor_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label)));
        monitorDevicesCache_.push_back(m.deviceName);
        if (!config_.targetMonitorDevice.empty() && m.deviceName == config_.targetMonitorDevice) {
            selectedIdx = idx;
        }
    }
    SendMessageW(hComboMonitor_, CB_SETCURSEL, selectedIdx, 0);

    SendMessageW(hCheckSingleSecondary_, BM_SETCHECK,
                 config_.skipIfSecondaryOccupied ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(hCheckAutoStart_, BM_SETCHECK, config_.startWithWindows ? BST_CHECKED : BST_UNCHECKED, 0);
    RefreshRunningAppsList();
}

void TrayUI::RefreshRunningAppsList() {
    SendMessageW(hListRunning_, LB_RESETCONTENT, 0, 0);
    runningAppsCache_ = WindowWatcher::GetRunningAppWindows();

    for (const auto& item : runningAppsCache_) {
        std::wstring title = item.windowTitle;
        if (title.size() > 36) title = title.substr(0, 36) + L"...";
        std::wstring line = item.processName + L"  —  " + title;
        SendMessageW(hListRunning_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
}

void TrayUI::AddTextItemToList(HWND hEdit, HWND hList) {
    wchar_t buf[256] = {};
    GetWindowTextW(hEdit, buf, static_cast<int>(std::size(buf)));
    std::wstring val = Trim(buf);
    if (val.empty()) return;

    if (!ListBoxContainsInsensitive(hList, val)) {
        SendMessageW(hList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(val.c_str()));
    }
    SetWindowTextW(hEdit, L"");
}

void TrayUI::RemoveSelectedFromList(HWND hList) {
    int sel = static_cast<int>(SendMessageW(hList, LB_GETCURSEL, 0, 0));
    if (sel != LB_ERR) {
        SendMessageW(hList, LB_DELETESTRING, sel, 0);
    }
}

void TrayUI::MoveListItem(HWND hList, int delta) {
    int count = static_cast<int>(SendMessageW(hList, LB_GETCOUNT, 0, 0));
    int sel = static_cast<int>(SendMessageW(hList, LB_GETCURSEL, 0, 0));
    if (sel == LB_ERR) return;

    int target = sel + delta;
    if (target < 0 || target >= count) return;

    int len = static_cast<int>(SendMessageW(hList, LB_GETTEXTLEN, sel, 0));
    if (len <= 0) return;

    std::wstring text(len + 1, L'\0');
    SendMessageW(hList, LB_GETTEXT, sel, reinterpret_cast<LPARAM>(text.data()));
    text.resize(len);

    SendMessageW(hList, LB_DELETESTRING, sel, 0);
    SendMessageW(hList, LB_INSERTSTRING, target, reinterpret_cast<LPARAM>(text.c_str()));
    SendMessageW(hList, LB_SETCURSEL, target, 0);
}

void TrayUI::ApplySettingsFromUI() {
    config_.moveApps = ReadListBoxItems(hListMoveApps_);
    config_.triggerFilters = ReadListBoxItems(hListTriggers_);

    int monIdx = static_cast<int>(SendMessageW(hComboMonitor_, CB_GETCURSEL, 0, 0));
    if (monIdx >= 0 && monIdx < static_cast<int>(monitorDevicesCache_.size())) {
        config_.targetMonitorDevice = monitorDevicesCache_[monIdx];
    } else {
        config_.targetMonitorDevice.clear();
    }

    config_.skipIfSecondaryOccupied =
        (SendMessageW(hCheckSingleSecondary_, BM_GETCHECK, 0, 0) == BST_CHECKED);

    bool wantAutoStart = (SendMessageW(hCheckAutoStart_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    config_.startWithWindows = wantAutoStart;
    SetAutoStartEnabled(wantAutoStart);

    SaveConfig(config_);
    watcher_.SetConfig(config_);
    UpdateTrayTooltip();
}

LRESULT CALLBACK TrayUI::TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TrayUI* self = reinterpret_cast<TrayUI*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<TrayUI*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return 0;
    }

    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_TRAYICON:
        if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
            self->ShowContextMenu();
        } else if (lParam == WM_LBUTTONDBLCLK) {
            self->OpenSettingsWindow();
        }
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_TOGGLE_ENABLE:
            self->config_.enabled = !self->config_.enabled;
            SaveConfig(self->config_);
            self->watcher_.SetConfig(self->config_);
            self->UpdateTrayTooltip();
            break;
        case IDM_OPEN_SETTINGS:
            self->OpenSettingsWindow();
            break;
        case IDM_TOGGLE_AUTOSTART:
            self->config_.startWithWindows = !self->config_.startWithWindows;
            SetAutoStartEnabled(self->config_.startWithWindows);
            if (self->hCheckAutoStart_ && IsWindow(self->hCheckAutoStart_)) {
                SendMessageW(self->hCheckAutoStart_, BM_SETCHECK,
                             self->config_.startWithWindows ? BST_CHECKED : BST_UNCHECKED, 0);
            }
            break;
        case IDM_CHECK_UPDATE:
            self->updateWindow_.Show(self->settingsHwnd_);
            break;
        case IDM_EXIT:
            PostQuitMessage(0);
            break;
        }
        return 0;

    case WM_DESTROY:
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK TrayUI::SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TrayUI* self = reinterpret_cast<TrayUI*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<TrayUI*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->CreateSettingsControls(hwnd);
        self->PopulateSettingsControls();
        return 0;
    }

    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_BTN_REFRESH:
            self->RefreshRunningAppsList();
            break;
        case IDC_BTN_ADD_FROM_RUNNING_MOVE: {
            int sel = static_cast<int>(SendMessageW(self->hListRunning_, LB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(self->runningAppsCache_.size())) {
                const auto& proc = self->runningAppsCache_[sel].processName;
                if (!ListBoxContainsInsensitive(self->hListMoveApps_, proc)) {
                    SendMessageW(self->hListMoveApps_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(proc.c_str()));
                }
            }
            break;
        }
        case IDC_BTN_ADD_FROM_RUNNING_TRIG: {
            int sel = static_cast<int>(SendMessageW(self->hListRunning_, LB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(self->runningAppsCache_.size())) {
                const auto& proc = self->runningAppsCache_[sel].processName;
                if (!ListBoxContainsInsensitive(self->hListTriggers_, proc)) {
                    SendMessageW(self->hListTriggers_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(proc.c_str()));
                }
            }
            break;
        }
        case IDC_BTN_ADD_MOVE:
            self->AddTextItemToList(self->hEditMoveApp_, self->hListMoveApps_);
            break;
        case IDC_BTN_DEL_MOVE:
            self->RemoveSelectedFromList(self->hListMoveApps_);
            break;
        case IDC_BTN_MOVE_UP:
            self->MoveListItem(self->hListMoveApps_, -1);
            break;
        case IDC_BTN_MOVE_DOWN:
            self->MoveListItem(self->hListMoveApps_, 1);
            break;
        case IDC_BTN_ADD_TRIG:
            self->AddTextItemToList(self->hEditTrigger_, self->hListTriggers_);
            break;
        case IDC_BTN_DEL_TRIG:
            self->RemoveSelectedFromList(self->hListTriggers_);
            break;
        case IDC_BTN_UPDATE:
            self->updateWindow_.Show(hwnd);
            break;
        case IDC_BTN_SAVE:
            self->ApplySettingsFromUI();
            MessageBoxW(hwnd, L"설정이 저장되고 적용되었습니다.", L"AutoMonitorMover", MB_OK | MB_ICONINFORMATION);
            break;
        case IDC_BTN_CLOSE:
            DestroyWindow(hwnd);
            break;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        self->settingsHwnd_ = nullptr;
        self->hListRunning_ = nullptr;
        self->hListMoveApps_ = nullptr;
        self->hEditMoveApp_ = nullptr;
        self->hListTriggers_ = nullptr;
        self->hEditTrigger_ = nullptr;
        self->hComboMonitor_ = nullptr;
        self->hCheckSingleSecondary_ = nullptr;
        self->hCheckAutoStart_ = nullptr;
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
