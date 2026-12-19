#include "config.h"

#include <windows.h>
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <sstream>

namespace {

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                                  nullptr, 0, nullptr, nullptr);
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                        out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::wstring JoinList(const std::vector<std::wstring>& items) {
    std::wstring result;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) result += L"|";
        result += items[i];
    }
    return result;
}

std::vector<std::wstring> SplitList(const std::wstring& raw) {
    std::vector<std::wstring> items;
    std::wstringstream ss(raw);
    std::wstring item;
    while (std::getline(ss, item, L'|')) {
        item = Trim(item);
        if (!item.empty()) {
            items.push_back(item);
        }
    }
    return items;
}

constexpr wchar_t kRunRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"AutoMonitorMover";

} // namespace

std::wstring ToLower(const std::wstring& s) {
    std::wstring out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return out;
}

std::wstring Trim(const std::wstring& s) {
    size_t start = 0;
    while (start < s.size() && std::iswspace(s[start])) ++start;
    size_t end = s.size();
    while (end > start && std::iswspace(s[end - 1])) --end;
    return s.substr(start, end - start);
}

int FindMatchingRuleIndex(const std::wstring& processName, const std::wstring& windowTitle,
                          const std::vector<std::wstring>& rules) {
    if (rules.empty()) return -1;
    std::wstring procLower = ToLower(processName);
    std::wstring titleLower = ToLower(windowTitle);

    for (size_t i = 0; i < rules.size(); ++i) {
        std::wstring ruleLower = ToLower(Trim(rules[i]));
        if (ruleLower.empty()) continue;

        // If rule ends with .exe, match process name
        if (ruleLower.size() > 4 && ruleLower.substr(ruleLower.size() - 4) == L".exe") {
            if (procLower == ruleLower) return static_cast<int>(i);
        } else {
            // Match either process name substring or window title substring
            if (procLower.find(ruleLower) != std::wstring::npos) return static_cast<int>(i);
            if (titleLower.find(ruleLower) != std::wstring::npos) return static_cast<int>(i);
        }
    }
    return -1;
}

bool MatchesRuleList(const std::wstring& processName, const std::wstring& windowTitle,
                     const std::vector<std::wstring>& rules) {
    return FindMatchingRuleIndex(processName, windowTitle, rules) >= 0;
}

std::wstring GetExeDirectory() {
    wchar_t buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring path(buf, len);
    size_t pos = path.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : path.substr(0, pos);
}

std::wstring GetConfigFilePath() {
    return GetExeDirectory() + L"\\config.ini";
}

AppConfig LoadConfig() {
    AppConfig cfg;
    cfg.startWithWindows = IsAutoStartEnabled();

    std::ifstream in(WideToUtf8(GetConfigFilePath()), std::ios::binary);
    if (!in.is_open()) {
        // Sensible defaults for first run (top = highest priority to stay on primary)
        cfg.moveApps = {L"Antigravity.exe", L"Spotify.exe"};
        SaveConfig(cfg);
        return cfg;
    }

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        std::wstring key = Trim(Utf8ToWide(line.substr(0, eq)));
        std::wstring val = Trim(Utf8ToWide(line.substr(eq + 1)));

        if (key == L"enabled") {
            cfg.enabled = (val != L"0" && ToLower(val) != L"false");
        } else if (key == L"skip_if_secondary_occupied") {
            cfg.skipIfSecondaryOccupied = (val != L"0" && ToLower(val) != L"false");
        } else if (key == L"target_monitor") {
            cfg.targetMonitorDevice = val;
        } else if (key == L"move_apps") {
            cfg.moveApps = SplitList(val);
        } else if (key == L"trigger_filters") {
            cfg.triggerFilters = SplitList(val);
        }
    }
    return cfg;
}

bool SaveConfig(const AppConfig& config) {
    std::ofstream out(WideToUtf8(GetConfigFilePath()), std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    out << "# AutoMonitorMover Configuration (UTF-8)\n";
    out << "enabled=" << (config.enabled ? "1" : "0") << "\n";
    out << "skip_if_secondary_occupied=" << (config.skipIfSecondaryOccupied ? "1" : "0") << "\n";
    out << "target_monitor=" << WideToUtf8(config.targetMonitorDevice) << "\n";
    out << "move_apps=" << WideToUtf8(JoinList(config.moveApps)) << "\n";
    out << "trigger_filters=" << WideToUtf8(JoinList(config.triggerFilters)) << "\n";
    return true;
}

bool IsAutoStartEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    LONG res = RegQueryValueExW(hKey, kRunValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(hKey);
    return (res == ERROR_SUCCESS && size > 0);
}

bool SetAutoStartEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    LONG res = ERROR_SUCCESS;
    if (enable) {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring quoted = std::wstring(L"\"") + exePath + L"\"";
        res = RegSetValueExW(hKey, kRunValueName, 0, REG_SZ,
                             reinterpret_cast<const BYTE*>(quoted.c_str()),
                             static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t)));
    } else {
        res = RegDeleteValueW(hKey, kRunValueName);
        if (res == ERROR_FILE_NOT_FOUND) res = ERROR_SUCCESS;
    }
    RegCloseKey(hKey);
    return (res == ERROR_SUCCESS);
}
