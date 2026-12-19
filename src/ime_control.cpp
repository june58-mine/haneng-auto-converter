#include "ime_control.h"

#include <imm.h>

namespace haneng {
namespace {

constexpr WPARAM kImcGetConversionMode = 0x0001;
constexpr WPARAM kImcSetConversionMode = 0x0002;
constexpr UINT kTimeoutMs = 30;

} // namespace

int GetImeContextInfo(HKL& outHkl, HWND& outImeWnd, DWORD& outConvMode) {
    outHkl = nullptr;
    outImeWnd = nullptr;
    outConvMode = 0;

    HWND fg = GetForegroundWindow();
    if (!fg) return -1;

    GUITHREADINFO gti{};
    gti.cbSize = sizeof(gti);
    HWND hwndFocus = nullptr;
    HWND hwndActive = nullptr;
    if (GetGUIThreadInfo(0, &gti)) {
        hwndActive = gti.hwndActive;
        hwndFocus = gti.hwndFocus;
    }

    HWND target = hwndFocus ? hwndFocus : (hwndActive ? hwndActive : fg);
    DWORD tid = GetWindowThreadProcessId(target, nullptr);
    HKL hkl = GetKeyboardLayout(tid);
    outHkl = hkl;

    if (LOWORD(reinterpret_cast<UINT_PTR>(hkl)) != 0x0412)
        return 0;

    HWND imeWnd = ImmGetDefaultIMEWnd(target);
    if (!imeWnd) imeWnd = ImmGetDefaultIMEWnd(fg);
    if (!imeWnd) return -1;
    outImeWnd = imeWnd;

    DWORD_PTR res = 0;
    if (!SendMessageTimeoutW(imeWnd, WM_IME_CONTROL, kImcGetConversionMode, 0,
                             SMTO_ABORTIFHUNG, kTimeoutMs, &res)) {
        outImeWnd = nullptr;
        return -1;
    }

    outConvMode = static_cast<DWORD>(res);
    return (outConvMode & 1) ? 1 : 0;
}

int GetImeHangulState() {
    HKL hkl = nullptr;
    HWND imeWnd = nullptr;
    DWORD convMode = 0;
    return GetImeContextInfo(hkl, imeWnd, convMode);
}

void TrySetImeKoreanSafe(HWND expectedHwnd, const bool& typedSinceForeground) {
    if (typedSinceForeground || GetForegroundWindow() != expectedHwnd)
        return;

    HKL hkl = nullptr;
    HWND imeWnd = nullptr;
    DWORD convMode = 0;
    int state = GetImeContextInfo(hkl, imeWnd, convMode);
    if (state != 0 || LOWORD(reinterpret_cast<UINT_PTR>(hkl)) != 0x0412 || !imeWnd)
        return;

    if (typedSinceForeground || GetForegroundWindow() != expectedHwnd)
        return;

    // Idempotent Korean-mode request only. Never send VK_HANGUL toggle!
    DWORD_PTR res = 0;
    SendMessageTimeoutW(imeWnd, WM_IME_CONTROL, kImcSetConversionMode,
                        static_cast<LPARAM>(convMode | 1u),
                        SMTO_ABORTIFHUNG, kTimeoutMs, &res);
}

} // namespace haneng
