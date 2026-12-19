#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace haneng {

using SettingsSavedCallback = void (*)();

void ShowSettingsGui(HINSTANCE hInst, HWND ownerWnd, SettingsSavedCallback onSaved);
void DestroySettingsGui();

} // namespace haneng
