#pragma once

#include <string>
#include <vector>

struct AppConfig {
    bool enabled = true;
    bool startWithWindows = false;
    bool skipIfSecondaryOccupied = true; // Do not move if secondary monitor already has a maximized/fullscreen app
    std::wstring targetMonitorDevice; // Empty = auto-select first secondary monitor
    std::vector<std::wstring> moveApps;      // Process names (e.g. Spotify.exe) or title keywords
    std::vector<std::wstring> triggerFilters; // Empty = any other app on primary monitor
};

std::wstring GetExeDirectory();
std::wstring GetConfigFilePath();

AppConfig LoadConfig();
bool SaveConfig(const AppConfig& config);

bool IsAutoStartEnabled();
bool SetAutoStartEnabled(bool enable);

// Case-insensitive substring/exact helpers
std::wstring ToLower(const std::wstring& s);
std::wstring Trim(const std::wstring& s);
int FindMatchingRuleIndex(const std::wstring& processName, const std::wstring& windowTitle,
                          const std::vector<std::wstring>& rules);
bool MatchesRuleList(const std::wstring& processName, const std::wstring& windowTitle,
                     const std::vector<std::wstring>& rules);
