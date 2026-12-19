#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include "hangul_core.h"
#include "ime_control.h"
#include "settings.h"
#include "settings_gui.h"
#include "updater.h"

#include <cwctype>
#include <string>
#include <unordered_set>
#include <vector>

namespace haneng {
namespace {

constexpr const wchar_t* kMsgWndClass = L"HanEngAutoConverterMsgWnd";
constexpr const wchar_t* kSingleMutexName = L"Local\\HanEngAutoConverter_SingleInstance";

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT_PTR TIMER_CONVERT = 1;
constexpr UINT_PTR TIMER_AUTO_KOR = 2;
constexpr UINT kConvertDelayMs = 25;
constexpr UINT kAutoKorDelayMs = 80;
constexpr ULONGLONG kBufferTimeoutMs = 60000;
constexpr std::size_t kMaxBufferLen = 100;

enum TrayMenuId : UINT {
    IDM_SETTINGS = 2001,
    IDM_UPDATE   = 2002,
    IDM_PAUSE    = 2003,
    IDM_AUTOKOR  = 2004,
    IDM_CLEAR    = 2005,
    IDM_EXIT     = 2006,
};

struct PendingConversion {
    bool active = false;
    bool doEng2Kor = false;
    bool doKor2Eng = false;
    HWND hwnd = nullptr;
    std::size_t engLen = 0;
    std::wstring engConverted;
    std::size_t korScreenLen = 0;
    std::string korRaw;
};

struct AppState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HICON trayIcon = nullptr;
    UINT msgTaskbarCreated = 0;
    HWINEVENTHOOK winEventHook = nullptr;
    HANDLE mutex = nullptr;

    std::string engBuf;
    KorImeTracker korTracker;
    HWND lastHwnd = nullptr;
    ULONGLONG lastTick = 0;

    bool isPaused = false;
    bool isConverting = false;
    bool hangulKeyDown = false;
    bool typedSinceForeground = false;

    HWND pendingAutoKorHwnd = nullptr;
    PendingConversion pendingConvert;
    std::unordered_set<HWND> seenHwnds;
};

AppState g_app;

void ClearAllBuffers() {
    g_app.engBuf.clear();
    g_app.korTracker.Reset();
}

void CancelPendingConvert() {
    if (g_app.pendingConvert.active) {
        KillTimer(g_app.hwnd, TIMER_CONVERT);
        g_app.pendingConvert = PendingConversion{};
    }
}

void CancelPendingAutoKorean() {
    g_app.typedSinceForeground = true;
    if (g_app.pendingAutoKorHwnd != nullptr) {
        KillTimer(g_app.hwnd, TIMER_AUTO_KOR);
        HWND cur = GetForegroundWindow();
        if (cur) g_app.seenHwnds.insert(cur);
        g_app.pendingAutoKorHwnd = nullptr;
    }
}

std::wstring BuildTrayTooltip() {
    std::wstring tip = std::wstring(Settings::APP_NAME) + L" v" + Settings::APP_VERSION;
    tip += g_app.isPaused ? L" (일시정지)" : L" (한/영 키 1회)";
    return tip;
}

void AddOrUpdateTrayIcon(bool add) {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_app.hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = g_app.trayIcon;
    std::wstring tip = BuildTrayTooltip();
    wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &nid);
}

void RemoveTrayIcon() {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_app.hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

void SyncTrayMenu() {
    AddOrUpdateTrayIcon(false);
}

void ShowTrayMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"설정...");
    SetMenuDefaultItem(menu, IDM_SETTINGS, FALSE);
    AppendMenuW(menu, MF_STRING, IDM_UPDATE, L"업데이트 확인...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_app.isPaused ? MF_UNCHECKED : MF_CHECKED), IDM_PAUSE, L"자동 변환 활성화");
    AppendMenuW(menu, MF_STRING | (Settings::EnableAutoKoreanStart ? MF_CHECKED : MF_UNCHECKED), IDM_AUTOKOR, L"새 앱 한글 자동 시작");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_CLEAR, L"버퍼 초기화");
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"종료");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(g_app.hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_app.hwnd, nullptr);
    PostMessageW(g_app.hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

bool IsShortcutModifierDown() {
    return (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0 ||
           (GetAsyncKeyState(VK_LMENU) & 0x8000) != 0 ||
           (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 ||
           (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;
}

bool IsStandaloneModifier(USHORT vkey) {
    switch (vkey) {
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_MENU: case VK_LMENU: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
        case VK_CAPITAL:
            return true;
        default:
            return false;
    }
}

bool IsBufferResetKey(USHORT vkey) {
    switch (vkey) {
        case VK_TAB: case VK_RETURN: case VK_ESCAPE:
        case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
        case VK_INSERT: case VK_DELETE:
            return true;
        default:
            return false;
    }
}

bool IsHangulToggleKey(const RAWKEYBOARD& kb, HKL fgHkl) {
    if (kb.VKey == VK_HANGUL) return true;
    if (kb.MakeCode == 0x72 || kb.MakeCode == 0xF2) return true;

    bool isKoreanLayout = (LOWORD(reinterpret_cast<UINT_PTR>(fgHkl)) == 0x0412);
    if (!isKoreanLayout) return false;

    int kbSubtype = GetKeyboardType(1);
    if (kb.VKey == VK_MENU && (kb.Flags & RI_KEY_E0) && kb.MakeCode == 0x38 && kbSubtype == 3)
        return true;
    if (kb.VKey == VK_CONTROL && (kb.Flags & RI_KEY_E0) && kb.MakeCode == 0x1D && kbSubtype == 4)
        return true;
    return false;
}

std::string LTrimStr(const std::string& s) {
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
    return s.substr(i);
}

std::string LastSpaceToken(const std::string& s) {
    std::size_t pos = s.find_last_of(' ');
    return (pos == std::string::npos) ? s : s.substr(pos + 1);
}

void SendBackspacesAndText(std::size_t backspaceCount, const std::wstring& text) {
    g_app.isConverting = true;

    if (backspaceCount > 0) {
        std::vector<INPUT> inputs;
        inputs.reserve(backspaceCount * 2);
        for (std::size_t i = 0; i < backspaceCount; ++i) {
            INPUT down{};
            down.type = INPUT_KEYBOARD;
            down.ki.wVk = VK_BACK;
            inputs.push_back(down);

            INPUT up{};
            up.type = INPUT_KEYBOARD;
            up.ki.wVk = VK_BACK;
            up.ki.dwFlags = KEYEVENTF_KEYUP;
            inputs.push_back(up);
        }
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    }

    if (!text.empty()) {
        Sleep(12);
        std::vector<INPUT> inputs;
        inputs.reserve(text.size() * 2);
        for (wchar_t ch : text) {
            INPUT down{};
            down.type = INPUT_KEYBOARD;
            down.ki.wScan = static_cast<WORD>(ch);
            down.ki.dwFlags = KEYEVENTF_UNICODE;
            inputs.push_back(down);

            INPUT up{};
            up.type = INPUT_KEYBOARD;
            up.ki.wScan = static_cast<WORD>(ch);
            up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
            inputs.push_back(up);
        }
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    }

    g_app.isConverting = false;
}

std::wstring Utf16FromAscii(const std::string& s) {
    std::wstring out;
    out.reserve(s.size());
    for (char ch : s) out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(ch)));
    return out;
}

void HandleChar(char ch) {
    if (g_app.isPaused || g_app.isConverting)
        return;

    HWND fg = GetForegroundWindow();
    if (!fg) return;
    if (fg != g_app.lastHwnd) {
        ClearAllBuffers();
        g_app.lastHwnd = fg;
    }

    ULONGLONG now = GetTickCount64();
    if ((!g_app.engBuf.empty() || !g_app.korTracker.GetRawText().empty()) &&
        (now - g_app.lastTick > kBufferTimeoutMs)) {
        ClearAllBuffers();
    }
    g_app.lastTick = now;

    if (Settings::EnableEngToKor) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
            g_app.engBuf.push_back(ch);
            if (g_app.engBuf.size() > kMaxBufferLen)
                g_app.engBuf.erase(0, g_app.engBuf.size() - kMaxBufferLen);
        } else if (ch == ' ') {
            if (g_app.engBuf.empty() || g_app.engBuf.back() == ' ') {
                g_app.engBuf.clear();
            } else {
                std::string lastTok = LastSpaceToken(g_app.engBuf);
                if (IsValidKoreanToken(lastTok))
                    g_app.engBuf.push_back(' ');
                else
                    g_app.engBuf.clear();
            }
        } else if (ch == ',' || ch == '.' || ch == '?' || ch == '!') {
            if (!g_app.engBuf.empty() && IsValidKoreanSequence(g_app.engBuf))
                g_app.engBuf.push_back(ch);
            else
                g_app.engBuf.clear();
        } else {
            g_app.engBuf.clear();
        }
    }

    if (Settings::EnableKorToEng) {
        if (ch == ' ') {
            std::string rawNow = g_app.korTracker.GetRawText();
            if (rawNow.empty() || rawNow.back() == ' ') {
                g_app.korTracker.Reset();
            } else {
                std::string lastTok = LastSpaceToken(rawNow);
                if (IsMistypedEnglishToken(lastTok))
                    g_app.korTracker.FeedChar(' ');
                else
                    g_app.korTracker.Reset();
            }
        } else if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                   (ch >= '0' && ch <= '9') ||
                   ch == ',' || ch == '.' || ch == '?' || ch == '!' ||
                   ch == '-' || ch == '_' || ch == '/' || ch == ':' ||
                   ch == '@' || ch == '\'') {
            g_app.korTracker.FeedChar(ch);
            g_app.korTracker.LimitLength(kMaxBufferLen);
        } else {
            g_app.korTracker.Reset();
        }
    }
}

void OnHangulKeyPressed() {
    if (g_app.isPaused || g_app.isConverting)
        return;

    CancelPendingAutoKorean();
    CancelPendingConvert();

    if (IsShortcutModifierDown()) {
        ClearAllBuffers();
        return;
    }

    std::string engRaw = LTrimStr(g_app.engBuf);
    std::string korRaw;
    std::size_t korScreenLen = 0;
    bool doKor2Eng = false;
    if (Settings::EnableKorToEng)
        doKor2Eng = ShouldConvertKorToEng(g_app.korTracker, korRaw, korScreenLen);

    HWND lastHwnd = g_app.lastHwnd;
    ULONGLONG lastTick = g_app.lastTick;
    ClearAllBuffers();

    if (engRaw.empty() && !doKor2Eng)
        return;
    if (GetTickCount64() - lastTick > kBufferTimeoutMs)
        return;
    if (GetForegroundWindow() != lastHwnd)
        return;

    std::wstring engConverted;
    bool doEng2Kor = Settings::EnableEngToKor && !engRaw.empty() && ShouldConvertEngToKor(engRaw, engConverted);
    if (!doEng2Kor && !doKor2Eng)
        return;

    g_app.pendingConvert.active = true;
    g_app.pendingConvert.doEng2Kor = doEng2Kor;
    g_app.pendingConvert.doKor2Eng = doKor2Eng;
    g_app.pendingConvert.hwnd = lastHwnd;
    g_app.pendingConvert.engLen = engRaw.size();
    g_app.pendingConvert.engConverted = std::move(engConverted);
    g_app.pendingConvert.korScreenLen = korScreenLen;
    g_app.pendingConvert.korRaw = std::move(korRaw);

    SetTimer(g_app.hwnd, TIMER_CONVERT, kConvertDelayMs, nullptr);
}

void OnConvertTimer() {
    KillTimer(g_app.hwnd, TIMER_CONVERT);
    if (!g_app.pendingConvert.active) return;

    PendingConversion pc = std::move(g_app.pendingConvert);
    g_app.pendingConvert = PendingConversion{};

    if (g_app.isPaused || g_app.isConverting) return;
    if (GetForegroundWindow() != pc.hwnd) return;

    int newMode = GetImeHangulState();
    if (newMode == 1 && pc.doEng2Kor) {
        SendBackspacesAndText(pc.engLen, pc.engConverted);
    } else if (newMode == 0 && pc.doKor2Eng) {
        SendBackspacesAndText(pc.korScreenLen, Utf16FromAscii(pc.korRaw));
    }
}

void PruneSeenHwnds() {
    if (g_app.seenHwnds.size() <= 200) return;
    for (auto it = g_app.seenHwnds.begin(); it != g_app.seenHwnds.end(); ) {
        if (!IsWindow(*it)) it = g_app.seenHwnds.erase(it);
        else ++it;
    }
}

bool IsIgnoredShellClass(const std::wstring& cls) {
    static const wchar_t* kClasses[] = {
        L"Shell_TrayWnd", L"Progman", L"WorkerW", L"NotifyIconOverflowWindow",
        L"TopLevelWindowForOverflowXamlIsland", L"MultitaskingViewFrame", L"TaskListThumbnailWnd"
    };
    for (const wchar_t* c : kClasses) {
        if (cls == c) return true;
    }
    return false;
}

std::wstring GetExeNameFromHwnd(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return {};
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return {};
    wchar_t path[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    std::wstring exe;
    if (QueryFullProcessImageNameW(hProc, 0, path, &size) && size > 0) {
        std::wstring full(path, size);
        std::size_t slash = full.find_last_of(L"\\/");
        exe = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
    }
    CloseHandle(hProc);
    return exe;
}

void OnAutoKorTimer() {
    KillTimer(g_app.hwnd, TIMER_AUTO_KOR);
    HWND target = g_app.pendingAutoKorHwnd;
    g_app.pendingAutoKorHwnd = nullptr;

    if (!target || g_app.typedSinceForeground || !Settings::EnableAutoKoreanStart ||
        g_app.isPaused || g_app.isConverting)
        return;
    if (GetForegroundWindow() != target) return;
    if (g_app.seenHwnds.count(target) > 0) return;

    DWORD pid = 0;
    GetWindowThreadProcessId(target, &pid);
    if (pid == GetCurrentProcessId()) {
        g_app.seenHwnds.insert(target);
        return;
    }

    wchar_t clsBuf[128] = {};
    GetClassNameW(target, clsBuf, 128);
    if (IsIgnoredShellClass(clsBuf)) return;

    PruneSeenHwnds();
    g_app.seenHwnds.insert(target);

    std::wstring exeName = GetExeNameFromHwnd(target);
    if (exeName.empty() || Settings::IsExcludedExe(exeName))
        return;

    TrySetImeKoreanSafe(target, g_app.typedSinceForeground);
}

void CALLBACK OnForegroundChanged(HWINEVENTHOOK, DWORD, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    ClearAllBuffers();
    CancelPendingConvert();
    g_app.typedSinceForeground = false;

    if (g_app.pendingAutoKorHwnd != nullptr) {
        KillTimer(g_app.hwnd, TIMER_AUTO_KOR);
        g_app.pendingAutoKorHwnd = nullptr;
    }

    if (!Settings::EnableAutoKoreanStart || g_app.isPaused || g_app.isConverting || !hwnd)
        return;
    if (g_app.seenHwnds.count(hwnd) > 0)
        return;

    g_app.pendingAutoKorHwnd = hwnd;
    SetTimer(g_app.hwnd, TIMER_AUTO_KOR, kAutoKorDelayMs, nullptr);
}

void HandleRawInput(HRAWINPUT hRawInput) {
    alignas(RAWINPUT) BYTE buf[128];
    UINT size = sizeof(buf);
    if (GetRawInputData(hRawInput, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1))
        return;

    const auto* raw = reinterpret_cast<const RAWINPUT*>(buf);
    // Ignore software-injected events (including our own SendInput)
    if (raw->header.hDevice == nullptr)
        return;

    if (raw->header.dwType == RIM_TYPEMOUSE) {
        USHORT btns = raw->data.mouse.usButtonFlags;
        if (btns & (RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_DOWN)) {
            CancelPendingAutoKorean();
            CancelPendingConvert();
            ClearAllBuffers();
        }
        return;
    }

    if (raw->header.dwType != RIM_TYPEKEYBOARD)
        return;

    const RAWKEYBOARD& kb = raw->data.keyboard;
    if (kb.VKey == 0xFF) return;
    if (kb.MakeCode == 0x2A && (kb.Flags & RI_KEY_E0)) return; // ignore fake shift

    bool isUp = (kb.Flags & RI_KEY_BREAK) != 0;

    HWND fg = GetForegroundWindow();
    DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    HKL fgHkl = GetKeyboardLayout(fgTid);

    if (IsHangulToggleKey(kb, fgHkl)) {
        if (isUp) {
            g_app.hangulKeyDown = false;
        } else if (!g_app.hangulKeyDown) {
            g_app.hangulKeyDown = true;
            OnHangulKeyPressed();
        }
        return;
    }

    if (isUp) return;

    if (g_app.isPaused || g_app.isConverting)
        return;

    if (IsStandaloneModifier(kb.VKey))
        return;

    // Any real non-modifier keydown cancels pending auto-Korean and pending conversion
    CancelPendingAutoKorean();
    CancelPendingConvert();

    if (kb.VKey == VK_BACK) {
        if (!g_app.engBuf.empty()) g_app.engBuf.pop_back();
        g_app.korTracker.Backspace();
        return;
    }

    if (IsShortcutModifierDown()) {
        ClearAllBuffers();
        return;
    }

    if (IsBufferResetKey(kb.VKey)) {
        ClearAllBuffers();
        return;
    }

    bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    bool caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
    bool numLock = (GetKeyState(VK_NUMLOCK) & 1) != 0;
    char ch = MapRawKeyToAscii(kb.VKey, shift, caps, numLock);
    if (ch != '\0') {
        HandleChar(ch);
    }
}

void RegisterRawInputs(HWND hwnd) {
    RAWINPUTDEVICE rids[2]{};
    // Keyboard
    rids[0].usUsagePage = 0x01;
    rids[0].usUsage = 0x06;
    rids[0].dwFlags = RIDEV_INPUTSINK;
    rids[0].hwndTarget = hwnd;
    // Mouse
    rids[1].usUsagePage = 0x01;
    rids[1].usUsage = 0x02;
    rids[1].dwFlags = RIDEV_INPUTSINK;
    rids[1].hwndTarget = hwnd;
    RegisterRawInputDevices(rids, 2, sizeof(RAWINPUTDEVICE));
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_app.msgTaskbarCreated != 0 && msg == g_app.msgTaskbarCreated) {
        AddOrUpdateTrayIcon(true);
        return 0;
    }

    switch (msg) {
        case WM_INPUT:
            HandleRawInput(reinterpret_cast<HRAWINPUT>(lParam));
            return 0;

        case WM_TIMER:
            if (wParam == TIMER_CONVERT) {
                OnConvertTimer();
                return 0;
            }
            if (wParam == TIMER_AUTO_KOR) {
                OnAutoKorTimer();
                return 0;
            }
            break;

        case WM_TRAYICON:
            if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU) {
                ShowTrayMenu();
                return 0;
            }
            if (LOWORD(lParam) == WM_LBUTTONDBLCLK) {
                ShowSettingsGui(g_app.hInst, hwnd, SyncTrayMenu);
                return 0;
            }
            break;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDM_SETTINGS:
                    ShowSettingsGui(g_app.hInst, hwnd, SyncTrayMenu);
                    return 0;
                case IDM_UPDATE:
                    CheckForUpdates(hwnd);
                    return 0;
                case IDM_PAUSE:
                    g_app.isPaused = !g_app.isPaused;
                    ClearAllBuffers();
                    CancelPendingConvert();
                    SyncTrayMenu();
                    return 0;
                case IDM_AUTOKOR:
                    Settings::EnableAutoKoreanStart = !Settings::EnableAutoKoreanStart;
                    Settings::Save();
                    SyncTrayMenu();
                    return 0;
                case IDM_CLEAR:
                    ClearAllBuffers();
                    return 0;
                case IDM_EXIT:
                    DestroyWindow(hwnd);
                    return 0;
            }
            break;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            CancelPendingConvert();
            KillTimer(hwnd, TIMER_AUTO_KOR);
            DestroySettingsGui();
            if (g_app.winEventHook) {
                UnhookWinEvent(g_app.winEventHook);
                g_app.winEventHook = nullptr;
            }
            RemoveTrayIcon();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ReplaceExistingInstance() {
    HWND existing = FindWindowW(kMsgWndClass, nullptr);
    if (!existing) return;

    DWORD pid = 0;
    GetWindowThreadProcessId(existing, &pid);
    PostMessageW(existing, WM_CLOSE, 0, 0);

    if (pid != 0) {
        HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
        if (hProc) {
            WaitForSingleObject(hProc, 1000);
            CloseHandle(hProc);
        }
    } else {
        Sleep(200);
    }
}

} // namespace
} // namespace haneng

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    using namespace haneng;

    ReplaceExistingInstance();

    g_app.mutex = CreateMutexW(nullptr, TRUE, kSingleMutexName);
    if (g_app.mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(g_app.mutex);
        return 0;
    }

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    g_app.hInst = hInstance;
    Settings::Load();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kMsgWndClass;
    if (!RegisterClassExW(&wc)) {
        if (g_app.mutex) CloseHandle(g_app.mutex);
        return 1;
    }

    // Hidden top-level window (NOT HWND_MESSAGE) so TaskbarCreated broadcasts arrive
    g_app.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kMsgWndClass, Settings::APP_NAME,
                                 WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInstance, nullptr);
    if (!g_app.hwnd) {
        if (g_app.mutex) CloseHandle(g_app.mutex);
        return 1;
    }

    g_app.msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_app.trayIcon = ExtractIconW(hInstance, L"shell32.dll", 43);
    if (!g_app.trayIcon) g_app.trayIcon = LoadIconW(nullptr, IDI_APPLICATION);
    AddOrUpdateTrayIcon(true);

    RegisterRawInputs(g_app.hwnd);

    g_app.winEventHook = SetWinEventHook(
        EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, OnForegroundChanged, 0, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_app.trayIcon) DestroyIcon(g_app.trayIcon);
    if (g_app.mutex) CloseHandle(g_app.mutex);
    return static_cast<int>(msg.wParam);
}
