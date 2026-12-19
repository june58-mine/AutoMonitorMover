#include "updater.h"
#include "resource.h"
#include "version.h"

#include <shellapi.h>
#include <winhttp.h>
#include <algorithm>
#include <sstream>
#include <thread>
#include <vector>

namespace {

constexpr UINT WM_UPDATE_CHECK_DONE = WM_APP + 10;
constexpr wchar_t kUpdateClassName[] = L"AutoMonitorMoverUpdateClass";

constexpr int IDC_UPD_STATUS = 4001;
constexpr int IDC_UPD_VERSIONS = 4002;
constexpr int IDC_UPD_NOTES = 4003;
constexpr int IDC_UPD_BTN_DOWNLOAD = 4004;
constexpr int IDC_UPD_BTN_RECHECK = 4005;
constexpr int IDC_UPD_BTN_CLOSE = 4006;

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::wstring UnescapeJsonString(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            char nxt = raw[++i];
            switch (nxt) {
            case 'n': out += "\r\n"; break;
            case 'r': break;
            case 't': out += "    "; break;
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            default: out += nxt; break;
            }
        } else {
            out += raw[i];
        }
    }
    return Utf8ToWide(out);
}

std::wstring ExtractJsonStringField(const std::string& json, const std::string& key, size_t startPos = 0) {
    std::string pattern = "\"" + key + "\"";
    size_t pos = json.find(pattern, startPos);
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return {};
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    ++pos;

    std::string val;
    bool escaped = false;
    for (size_t i = pos; i < json.size(); ++i) {
        char c = json[i];
        if (escaped) {
            val += '\\';
            val += c;
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else if (c == '"') {
            break;
        } else {
            val += c;
        }
    }
    return UnescapeJsonString(val);
}

std::vector<int> ParseVersionParts(const std::wstring& ver) {
    std::wstring clean = ver;
    if (!clean.empty() && (clean[0] == L'v' || clean[0] == L'V')) {
        clean = clean.substr(1);
    }
    std::vector<int> parts;
    std::wstringstream ss(clean);
    std::wstring token;
    while (std::getline(ss, token, L'.')) {
        int val = 0;
        for (wchar_t c : token) {
            if (c >= L'0' && c <= L'9') {
                val = val * 10 + (c - L'0');
            } else {
                break;
            }
        }
        parts.push_back(val);
    }
    while (parts.size() < 3) parts.push_back(0);
    return parts;
}

} // namespace

int CompareSemVer(const std::wstring& a, const std::wstring& b) {
    auto pa = ParseVersionParts(a);
    auto pb = ParseVersionParts(b);
    size_t n = std::max(pa.size(), pb.size());
    pa.resize(n, 0);
    pb.resize(n, 0);
    for (size_t i = 0; i < n; ++i) {
        if (pa[i] < pb[i]) return -1;
        if (pa[i] > pb[i]) return 1;
    }
    return 0;
}

UpdateCheckResult CheckGitHubLatestRelease() {
    UpdateCheckResult res;
    res.currentVersion = APP_VERSION_STR;

    HINTERNET hSession = WinHttpOpen(L"AutoMonitorMover/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        res.errorMessage = L"WinHTTP 세션을 초기화할 수 없습니다.";
        return res;
    }

    HINTERNET hConnect = WinHttpConnect(hSession, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        res.errorMessage = L"GitHub 서버에 연결할 수 없습니다.";
        return res;
    }

    std::wstring path = std::wstring(L"/repos/") + APP_GITHUB_OWNER + L"/" + APP_GITHUB_REPO + L"/releases/latest";
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.errorMessage = L"HTTP 요청을 생성할 수 없습니다.";
        return res;
    }

    WinHttpAddRequestHeaders(hRequest, L"Accept: application/vnd.github+json\r\n", -1, WINHTTP_ADDREQ_FLAG_ADD);

    std::string body;
    DWORD statusCode = 0;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {

        DWORD dwSize = sizeof(statusCode);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &dwSize, WINHTTP_NO_HEADER_INDEX);

        DWORD available = 0;
        while (WinHttpQueryDataAvailable(hRequest, &available) && available > 0) {
            std::string chunk(available, '\0');
            DWORD downloaded = 0;
            if (WinHttpReadData(hRequest, chunk.data(), available, &downloaded)) {
                body.append(chunk.data(), downloaded);
            } else {
                break;
            }
        }
    } else {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.errorMessage = L"네트워크 요청에 실패했습니다. 인터넷 연결을 확인해 주세요.";
        return res;
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (statusCode == 404) {
        res.success = true;
        res.updateAvailable = false;
        res.latestVersion = APP_VERSION_STR;
        res.releaseNotes = L"아직 GitHub에 등록된 릴리즈가 없습니다.";
        return res;
    }
    if (statusCode != 200) {
        res.errorMessage = L"GitHub API 응답 오류 (HTTP " + std::to_wstring(statusCode) + L")";
        return res;
    }

    res.latestVersion = ExtractJsonStringField(body, "tag_name");
    res.releaseUrl = ExtractJsonStringField(body, "html_url");
    res.downloadUrl = ExtractJsonStringField(body, "browser_download_url");
    res.releaseNotes = ExtractJsonStringField(body, "body");

    if (res.latestVersion.empty()) {
        res.errorMessage = L"릴리즈 버전 정보를 파싱할 수 없습니다.";
        return res;
    }

    res.success = true;
    res.updateAvailable = (CompareSemVer(res.currentVersion, res.latestVersion) < 0);
    return res;
}

UpdaterDialog::UpdaterDialog(HINSTANCE hInstance) : hInstance_(hInstance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kUpdateClassName;
    wc.hIcon = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = LoadIconW(hInstance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    RegisterClassExW(&wc);
}

UpdaterDialog::~UpdaterDialog() {
    Close();
}

void UpdaterDialog::Show(HWND parent) {
    if (hwnd_ && IsWindow(hwnd_)) {
        ShowWindow(hwnd_, SW_RESTORE);
        SetForegroundWindow(hwnd_);
        return;
    }

    font_ = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Malgun Gothic");
    boldFont_ = CreateFontW(-16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Malgun Gothic");

    constexpr int winW = 460;
    constexpr int winH = 340;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    hwnd_ = CreateWindowExW(
        0, kUpdateClassName, L"AutoMonitorMover 업데이트",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        sx, sy, winW, winH,
        parent, nullptr, hInstance_, this);

    if (hwnd_) {
        ShowWindow(hwnd_, SW_SHOW);
        ::UpdateWindow(hwnd_);
        StartAsyncCheck();
    }
}

void UpdaterDialog::Close() {
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
}

void UpdaterDialog::CreateControls(HWND hwnd) {
    auto Make = [&](const wchar_t* cls, const wchar_t* text, DWORD style,
                    int x, int y, int w, int h, int id, HFONT f) -> HWND {
        HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                                 x, y, w, h, hwnd,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                 hInstance_, nullptr);
        if (f) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        return c;
    };

    hLabelStatus_ = Make(L"STATIC", L"업데이트를 확인하는 중입니다...", 0, 18, 16, 410, 24, IDC_UPD_STATUS, boldFont_);
    std::wstring verInit = std::wstring(L"현재 버전: v") + APP_VERSION_STR + L"   |   최신 버전: 확인 중...";
    hLabelVersions_ = Make(L"STATIC", verInit.c_str(), 0, 18, 46, 410, 20, IDC_UPD_VERSIONS, font_);

    Make(L"STATIC", L"릴리즈 노트", 0, 18, 76, 200, 18, 0, font_);
    hEditNotes_ = Make(L"EDIT", L"",
                       WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                       18, 98, 410, 148, IDC_UPD_NOTES, font_);

    hBtnDownload_ = Make(L"BUTTON", L"다운로드 페이지 열기", BS_DEFPUSHBUTTON, 18, 258, 175, 32, IDC_UPD_BTN_DOWNLOAD, font_);
    EnableWindow(hBtnDownload_, FALSE);

    hBtnRecheck_ = Make(L"BUTTON", L"다시 확인", 0, 250, 258, 90, 32, IDC_UPD_BTN_RECHECK, font_);
    Make(L"BUTTON", L"닫기", 0, 346, 258, 82, 32, IDC_UPD_BTN_CLOSE, font_);
}

void UpdaterDialog::StartAsyncCheck() {
    if (checking_ || !hwnd_) return;
    checking_ = true;

    SetWindowTextW(hLabelStatus_, L"업데이트를 확인하는 중입니다...");
    std::wstring verInit = std::wstring(L"현재 버전: v") + APP_VERSION_STR + L"   |   최신 버전: 확인 중...";
    SetWindowTextW(hLabelVersions_, verInit.c_str());
    SetWindowTextW(hEditNotes_, L"");
    EnableWindow(hBtnDownload_, FALSE);
    EnableWindow(hBtnRecheck_, FALSE);

    HWND targetHwnd = hwnd_;
    std::thread([targetHwnd]() {
        auto* res = new UpdateCheckResult(CheckGitHubLatestRelease());
        if (!PostMessageW(targetHwnd, WM_UPDATE_CHECK_DONE, 0, reinterpret_cast<LPARAM>(res))) {
            delete res;
        }
    }).detach();
}

void UpdaterDialog::ApplyResult(const UpdateCheckResult& res) {
    checking_ = false;
    lastResult_ = res;
    EnableWindow(hBtnRecheck_, TRUE);

    if (!res.success) {
        SetWindowTextW(hLabelStatus_, L"업데이트 확인 실패");
        SetWindowTextW(hLabelVersions_, (L"현재 버전: v" + res.currentVersion).c_str());
        SetWindowTextW(hEditNotes_, res.errorMessage.c_str());
        return;
    }

    std::wstring verText = L"현재 버전: v" + res.currentVersion + L"   |   최신 버전: " + res.latestVersion;
    SetWindowTextW(hLabelVersions_, verText.c_str());

    if (res.updateAvailable) {
        SetWindowTextW(hLabelStatus_, L"새 업데이트가 있습니다!");
        EnableWindow(hBtnDownload_, TRUE);
    } else {
        SetWindowTextW(hLabelStatus_, L"최신 버전을 사용 중입니다.");
        EnableWindow(hBtnDownload_, !res.releaseUrl.empty());
    }

    SetWindowTextW(hEditNotes_, res.releaseNotes.empty() ? L"(릴리즈 노트 없음)" : res.releaseNotes.c_str());
}

LRESULT CALLBACK UpdaterDialog::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<UpdaterDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<UpdaterDialog*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->CreateControls(hwnd);
        return 0;
    }

    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_UPDATE_CHECK_DONE: {
        auto* res = reinterpret_cast<UpdateCheckResult*>(lParam);
        if (res) {
            self->ApplyResult(*res);
            delete res;
        }
        return 0;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_UPD_BTN_DOWNLOAD: {
            const std::wstring& url = !self->lastResult_.downloadUrl.empty()
                                          ? self->lastResult_.downloadUrl
                                          : self->lastResult_.releaseUrl;
            if (!url.empty()) {
                ShellExecuteW(hwnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            break;
        }
        case IDC_UPD_BTN_RECHECK:
            self->StartAsyncCheck();
            break;
        case IDC_UPD_BTN_CLOSE:
            DestroyWindow(hwnd);
            break;
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (self->font_) { DeleteObject(self->font_); self->font_ = nullptr; }
        if (self->boldFont_) { DeleteObject(self->boldFont_); self->boldFont_ = nullptr; }
        self->hwnd_ = nullptr;
        self->checking_ = false;
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
