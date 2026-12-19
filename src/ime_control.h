#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace haneng {

// Returns: 1 = Hangul (가), 0 = English (A), -1 = unknown / unavailable
int GetImeContextInfo(HKL& outHkl, HWND& outImeWnd, DWORD& outConvMode);
int GetImeHangulState();

// Idempotent Auto-Korean Start helper: uses ONLY IMC_SETCONVERSIONMODE (never sends VK_HANGUL!)
void TrySetImeKoreanSafe(HWND expectedHwnd, const bool& typedSinceForeground);

} // namespace haneng
