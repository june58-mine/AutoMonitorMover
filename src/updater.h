#pragma once

#include <windows.h>
#include <string>

struct UpdateCheckResult {
    bool success = false;
    bool updateAvailable = false;
    std::wstring currentVersion;
    std::wstring latestVersion;
    std::wstring releaseUrl;
    std::wstring downloadUrl;
    std::wstring releaseNotes;
    std::wstring errorMessage;
};

class UpdaterDialog {
public:
    explicit UpdaterDialog(HINSTANCE hInstance);
    ~UpdaterDialog();

    void Show(HWND parent = nullptr);
    void Close();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void CreateControls(HWND hwnd);
    void StartAsyncCheck();
    void ApplyResult(const UpdateCheckResult& res);

    HINSTANCE hInstance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    HFONT boldFont_ = nullptr;

    HWND hLabelStatus_ = nullptr;
    HWND hLabelVersions_ = nullptr;
    HWND hEditNotes_ = nullptr;
    HWND hBtnDownload_ = nullptr;
    HWND hBtnRecheck_ = nullptr;

    UpdateCheckResult lastResult_;
    bool checking_ = false;
};

UpdateCheckResult CheckGitHubLatestRelease();
int CompareSemVer(const std::wstring& a, const std::wstring& b);
