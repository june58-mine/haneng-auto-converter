#pragma once

#include <string>
#include <unordered_set>
#include <vector>

namespace haneng {

class Settings {
public:
    static constexpr const wchar_t* APP_NAME = L"HanEng Auto Converter";
    static constexpr const wchar_t* APP_VERSION = L"2.0.0";
    static constexpr const char* APP_VERSION_A = "2.0.0";
    static constexpr const wchar_t* GITHUB_REPO = L"june58-mine/haneng-auto-converter";

    static std::wstring ConfigDir();
    static std::wstring ConfigPath();
    static std::wstring StartupLnkPath();
    static const std::vector<std::wstring>& DefaultExcludedApps();

    static void Load();
    static void Save();
    static void SetExcludedList(const std::vector<std::wstring>& arr);
    static bool IsExcludedExe(const std::wstring& exeName);

    static bool IsStartupEnabled();
    static bool SetStartupEnabled(bool enable, HWND ownerWnd = nullptr);

    static bool EnableEngToKor;
    static bool EnableKorToEng;
    static bool EnableAutoKoreanStart;
    static std::vector<std::wstring> ExcludedApps;

private:
    static std::unordered_set<std::wstring> ExcludedMap_;
};

} // namespace haneng
