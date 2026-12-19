#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include "settings_gui.h"
#include "settings.h"
#include "updater.h"

#include <algorithm>
#include <cwctype>
#include <string>
#include <unordered_set>
#include <vector>

namespace haneng {
namespace {

constexpr const wchar_t* kSettingsWndClass = L"HanEngSettingsGuiWnd";

enum ControlId : int {
    IDC_CB_ENG2KOR = 101,
    IDC_CB_KOR2ENG = 102,
    IDC_CB_AUTOKOR = 103,
    IDC_CB_STARTUP = 104,
    IDC_LB_EXCL    = 105,
    IDC_BTN_REMOVE = 106,
    IDC_BTN_RESET  = 107,
    IDC_EDT_APP    = 108,
    IDC_BTN_ADD    = 109,
    IDC_BTN_BROWSE = 110,
    IDC_DDL_RUN    = 111,
    IDC_BTN_ADDRUN = 112,
    IDC_BTN_REFR   = 113,
    IDC_BTN_UPDATE = 114,
    IDC_BTN_SAVE   = 115,
    IDC_BTN_CANCEL = 116,
};

struct SettingsGuiState {
    HWND hwnd = nullptr;
    HFONT font = nullptr;
    HWND cbEng2Kor = nullptr;
    HWND cbKor2Eng = nullptr;
    HWND cbAutoKor = nullptr;
    HWND cbStartup = nullptr;
    HWND lbExcl = nullptr;
    HWND edtApp = nullptr;
    HWND ddlRunning = nullptr;
    std::vector<std::wstring> curExcl;
    SettingsSavedCallback onSaved = nullptr;
    bool classRegistered = false;
};

SettingsGuiState g_gui;

std::wstring ToLowerW(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t ch : s) out.push_back(static_cast<wchar_t>(towlower(ch)));
    return out;
}

std::wstring TrimW(const std::wstring& s) {
    std::size_t start = 0;
    while (start < s.size() && iswspace(s[start])) ++start;
    std::size_t end = s.size();
    while (end > start && iswspace(s[end - 1])) --end;
    return s.substr(start, end - start);
}

bool EndsWithExe(const std::wstring& s) {
    if (s.size() < 4) return false;
    return ToLowerW(s.substr(s.size() - 4)) == L".exe";
}

int ScaleDpi(int px, UINT dpi) {
    return MulDiv(px, static_cast<int>(dpi), 96);
}

UINT QueryWindowDpi(HWND hwnd) {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static GetDpiForWindowFn fn = reinterpret_cast<GetDpiForWindowFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    if (fn && hwnd) {
        UINT d = fn(hwnd);
        if (d > 0) return d;
    }
    HDC hdc = GetDC(hwnd);
    UINT d = hdc ? static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSY)) : 96;
    if (hdc) ReleaseDC(hwnd, hdc);
    return d ? d : 96;
}

std::wstring GetControlText(HWND ctrl) {
    int len = GetWindowTextLengthW(ctrl);
    if (len <= 0) return {};
    std::wstring buf(static_cast<std::size_t>(len) + 1, L'\0');
    GetWindowTextW(ctrl, buf.data(), len + 1);
    buf.resize(static_cast<std::size_t>(len));
    return buf;
}

struct EnumRunningCtx {
    DWORD myPid;
    std::unordered_set<std::wstring> seen;
    std::vector<std::wstring> list;
};

BOOL CALLBACK EnumRunningWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<EnumRunningCtx*>(lParam);
    if (!IsWindowVisible(hwnd)) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == ctx->myPid) return TRUE;

    if (GetWindowTextLengthW(hwnd) <= 0) return TRUE;

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return TRUE;

    wchar_t path[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    if (QueryFullProcessImageNameW(hProc, 0, path, &size) && size > 0) {
        std::wstring full(path, size);
        std::size_t slash = full.find_last_of(L"\\/");
        std::wstring exe = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
        if (!exe.empty()) {
            std::wstring lower = ToLowerW(exe);
            if (ctx->seen.insert(lower).second) {
                ctx->list.push_back(std::move(exe));
            }
        }
    }
    CloseHandle(hProc);
    return TRUE;
}

std::vector<std::wstring> GetRunningAppExes() {
    EnumRunningCtx ctx{};
    ctx.myPid = GetCurrentProcessId();
    EnumWindows(EnumRunningWindowsProc, reinterpret_cast<LPARAM>(&ctx));
    std::sort(ctx.list.begin(), ctx.list.end(), [](const std::wstring& a, const std::wstring& b) {
        return ToLowerW(a) < ToLowerW(b);
    });
    return ctx.list;
}

void RefreshExclList() {
    SendMessageW(g_gui.lbExcl, LB_RESETCONTENT, 0, 0);
    for (const auto& item : g_gui.curExcl) {
        SendMessageW(g_gui.lbExcl, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
    }
}

void RefreshRunningApps() {
    SendMessageW(g_gui.ddlRunning, CB_RESETCONTENT, 0, 0);
    auto running = GetRunningAppExes();
    for (const auto& exe : running) {
        SendMessageW(g_gui.ddlRunning, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(exe.c_str()));
    }
    if (!running.empty()) {
        SendMessageW(g_gui.ddlRunning, CB_SETCURSEL, 0, 0);
    }
}

void AddExeItem(const std::wstring& exeRaw) {
    std::wstring clean = TrimW(exeRaw);
    if (clean.empty()) return;
    if (!EndsWithExe(clean)) clean += L".exe";
    std::wstring lower = ToLowerW(clean);
    for (const auto& existing : g_gui.curExcl) {
        if (ToLowerW(existing) == lower) {
            SetWindowTextW(g_gui.edtApp, L"");
            return;
        }
    }
    g_gui.curExcl.push_back(std::move(clean));
    RefreshExclList();
    SetWindowTextW(g_gui.edtApp, L"");
}

void OnBrowseClick(HWND hwnd) {
    wchar_t fileBuf[MAX_PATH] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"실행 파일 (*.exe)\0*.exe\0모든 파일 (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"예외 앱 선택";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        std::wstring full(fileBuf);
        std::size_t slash = full.find_last_of(L"\\/");
        std::wstring name = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
        AddExeItem(name);
    }
}

void OnRemoveClick() {
    LRESULT idx = SendMessageW(g_gui.lbExcl, LB_GETCURSEL, 0, 0);
    if (idx == LB_ERR) return;
    LRESULT len = SendMessageW(g_gui.lbExcl, LB_GETTEXTLEN, static_cast<WPARAM>(idx), 0);
    if (len <= 0) return;
    std::wstring sel(static_cast<std::size_t>(len) + 1, L'\0');
    SendMessageW(g_gui.lbExcl, LB_GETTEXT, static_cast<WPARAM>(idx), reinterpret_cast<LPARAM>(sel.data()));
    sel.resize(static_cast<std::size_t>(len));

    for (auto it = g_gui.curExcl.begin(); it != g_gui.curExcl.end(); ++it) {
        if (*it == sel) {
            g_gui.curExcl.erase(it);
            break;
        }
    }
    RefreshExclList();
}

void OnResetClick() {
    g_gui.curExcl = Settings::DefaultExcludedApps();
    RefreshExclList();
}

void OnSaveClick(HWND hwnd) {
    Settings::EnableEngToKor = (SendMessageW(g_gui.cbEng2Kor, BM_GETCHECK, 0, 0) == BST_CHECKED);
    Settings::EnableKorToEng = (SendMessageW(g_gui.cbKor2Eng, BM_GETCHECK, 0, 0) == BST_CHECKED);
    Settings::EnableAutoKoreanStart = (SendMessageW(g_gui.cbAutoKor, BM_GETCHECK, 0, 0) == BST_CHECKED);
    Settings::SetExcludedList(g_gui.curExcl);
    Settings::Save();
    bool startupWanted = (SendMessageW(g_gui.cbStartup, BM_GETCHECK, 0, 0) == BST_CHECKED);
    Settings::SetStartupEnabled(startupWanted, hwnd);
    if (g_gui.onSaved) g_gui.onSaved();
    DestroyWindow(hwnd);
}

void ApplyFont(HWND ctrl) {
    if (g_gui.font) SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(g_gui.font), TRUE);
}

HWND AddCtrl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle,
             int x, int y, int w, int h, int id, UINT dpi) {
    HWND ctrl = CreateWindowExW(exStyle, cls, text, style | WS_CHILD | WS_VISIBLE,
                                ScaleDpi(x, dpi), ScaleDpi(y, dpi), ScaleDpi(w, dpi), ScaleDpi(h, dpi),
                                parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                GetModuleHandleW(nullptr), nullptr);
    ApplyFont(ctrl);
    return ctrl;
}

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (code == BN_CLICKED || id == IDOK || id == IDCANCEL) {
                switch (id) {
                    case IDC_BTN_ADD:    AddExeItem(GetControlText(g_gui.edtApp)); return 0;
                    case IDC_BTN_BROWSE: OnBrowseClick(hwnd); return 0;
                    case IDC_BTN_ADDRUN: AddExeItem(GetControlText(g_gui.ddlRunning)); return 0;
                    case IDC_BTN_REFR:   RefreshRunningApps(); return 0;
                    case IDC_BTN_REMOVE: OnRemoveClick(); return 0;
                    case IDC_BTN_RESET:  OnResetClick(); return 0;
                    case IDC_BTN_UPDATE: CheckForUpdates(hwnd); return 0;
                    case IDC_BTN_SAVE:
                    case IDOK:           OnSaveClick(hwnd); return 0;
                    case IDC_BTN_CANCEL:
                    case IDCANCEL:       DestroyWindow(hwnd); return 0;
                }
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (g_gui.font) {
                DeleteObject(g_gui.font);
                g_gui.font = nullptr;
            }
            g_gui.hwnd = nullptr;
            g_gui.cbEng2Kor = nullptr;
            g_gui.cbKor2Eng = nullptr;
            g_gui.cbAutoKor = nullptr;
            g_gui.cbStartup = nullptr;
            g_gui.lbExcl = nullptr;
            g_gui.edtApp = nullptr;
            g_gui.ddlRunning = nullptr;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

void ShowSettingsGui(HINSTANCE hInst, HWND ownerWnd, SettingsSavedCallback onSaved) {
    g_gui.onSaved = onSaved;
    if (g_gui.hwnd && IsWindow(g_gui.hwnd)) {
        ShowWindow(g_gui.hwnd, SW_SHOW);
        SetForegroundWindow(g_gui.hwnd);
        return;
    }

    if (!g_gui.classRegistered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = SettingsWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kSettingsWndClass;
        wc.hIcon = ExtractIconW(hInst, L"shell32.dll", 43);
        RegisterClassExW(&wc);
        g_gui.classRegistered = true;
    }

    g_gui.curExcl = Settings::ExcludedApps;

    UINT dpi = QueryWindowDpi(ownerWnd);
    std::wstring title = std::wstring(Settings::APP_NAME) + L" 설정";
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;

    RECT rc{0, 0, ScaleDpi(454, dpi), ScaleDpi(438, dpi)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int posX = (screenW - winW) / 2;
    int posY = (screenH - winH) / 2;

    HWND hwnd = CreateWindowExW(0, kSettingsWndClass, title.c_str(), style,
                                posX, posY, winW, winH, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return;
    g_gui.hwnd = hwnd;

    g_gui.font = CreateFontW(-MulDiv(9, static_cast<int>(dpi), 72), 0, 0, 0, FW_NORMAL,
                             FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                             L"Malgun Gothic");

    g_gui.cbEng2Kor = AddCtrl(hwnd, L"BUTTON", L"영문 오타 → 한글 변환 (한/영 키 1회)",
                              BS_AUTOCHECKBOX | WS_TABSTOP, 0, 16, 14, 420, 22, IDC_CB_ENG2KOR, dpi);
    g_gui.cbKor2Eng = AddCtrl(hwnd, L"BUTTON", L"한글 오타 → 영문 변환 (한/영 키 1회)",
                              BS_AUTOCHECKBOX | WS_TABSTOP, 0, 16, 40, 420, 22, IDC_CB_KOR2ENG, dpi);
    g_gui.cbAutoKor = AddCtrl(hwnd, L"BUTTON", L"새 프로그램 실행 시 한글(가)로 자동 시작",
                              BS_AUTOCHECKBOX | WS_TABSTOP, 0, 16, 66, 420, 22, IDC_CB_AUTOKOR, dpi);
    g_gui.cbStartup = AddCtrl(hwnd, L"BUTTON", L"Windows 시작 시 자동 실행",
                              BS_AUTOCHECKBOX | WS_TABSTOP, 0, 16, 92, 420, 22, IDC_CB_STARTUP, dpi);

    SendMessageW(g_gui.cbEng2Kor, BM_SETCHECK, Settings::EnableEngToKor ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_gui.cbKor2Eng, BM_SETCHECK, Settings::EnableKorToEng ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_gui.cbAutoKor, BM_SETCHECK, Settings::EnableAutoKoreanStart ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_gui.cbStartup, BM_SETCHECK, Settings::IsStartupEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);

    AddCtrl(hwnd, L"BUTTON", L"한글 자동 시작 예외 앱 (터미널 · 코드 에디터 등)",
            BS_GROUPBOX, 0, 14, 124, 426, 266, 0, dpi);

    g_gui.lbExcl = AddCtrl(hwnd, L"LISTBOX", L"",
                           LBS_SORT | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP,
                           WS_EX_CLIENTEDGE, 26, 148, 280, 148, IDC_LB_EXCL, dpi);
    AddCtrl(hwnd, L"BUTTON", L"선택 삭제", BS_PUSHBUTTON | WS_TABSTOP, 0, 316, 148, 110, 28, IDC_BTN_REMOVE, dpi);
    AddCtrl(hwnd, L"BUTTON", L"기본값 복원", BS_PUSHBUTTON | WS_TABSTOP, 0, 316, 184, 110, 28, IDC_BTN_RESET, dpi);

    g_gui.edtApp = AddCtrl(hwnd, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP,
                           WS_EX_CLIENTEDGE, 26, 306, 192, 24, IDC_EDT_APP, dpi);
    SendMessageW(g_gui.edtApp, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"예: Code.exe"));
    AddCtrl(hwnd, L"BUTTON", L"추가", BS_PUSHBUTTON | WS_TABSTOP, 0, 226, 305, 80, 26, IDC_BTN_ADD, dpi);
    AddCtrl(hwnd, L"BUTTON", L"찾아보기...", BS_PUSHBUTTON | WS_TABSTOP, 0, 316, 305, 110, 26, IDC_BTN_BROWSE, dpi);

    g_gui.ddlRunning = AddCtrl(hwnd, L"COMBOBOX", L"",
                               CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                               0, 26, 342, 192, 220, IDC_DDL_RUN, dpi);
    AddCtrl(hwnd, L"BUTTON", L"선택 추가", BS_PUSHBUTTON | WS_TABSTOP, 0, 226, 341, 80, 26, IDC_BTN_ADDRUN, dpi);
    AddCtrl(hwnd, L"BUTTON", L"목록 새로고침", BS_PUSHBUTTON | WS_TABSTOP, 0, 316, 341, 110, 26, IDC_BTN_REFR, dpi);

    AddCtrl(hwnd, L"BUTTON", L"업데이트 확인", BS_PUSHBUTTON | WS_TABSTOP, 0, 14, 398, 115, 28, IDC_BTN_UPDATE, dpi);
    std::wstring verText = std::wstring(L"v") + Settings::APP_VERSION;
    AddCtrl(hwnd, L"STATIC", verText.c_str(), SS_LEFT, 0, 139, 405, 90, 20, 0, dpi);
    AddCtrl(hwnd, L"BUTTON", L"저장", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 268, 398, 82, 28, IDC_BTN_SAVE, dpi);
    AddCtrl(hwnd, L"BUTTON", L"닫기", BS_PUSHBUTTON | WS_TABSTOP, 0, 358, 398, 82, 28, IDC_BTN_CANCEL, dpi);

    RefreshExclList();
    RefreshRunningApps();
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
}

void DestroySettingsGui() {
    if (g_gui.hwnd && IsWindow(g_gui.hwnd)) {
        DestroyWindow(g_gui.hwnd);
    }
}

} // namespace haneng
