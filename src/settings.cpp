#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

#include "settings.h"

#include <cwctype>

namespace haneng {

bool Settings::EnableEngToKor = true;
bool Settings::EnableKorToEng = true;
bool Settings::EnableAutoKoreanStart = true;
std::vector<std::wstring> Settings::ExcludedApps;
std::unordered_set<std::wstring> Settings::ExcludedMap_;

namespace {

std::wstring TrimWide(const std::wstring& s) {
    std::size_t start = 0;
    while (start < s.size() && iswspace(s[start])) ++start;
    std::size_t end = s.size();
    while (end > start && iswspace(s[end - 1])) --end;
    return s.substr(start, end - start);
}

std::wstring ToLowerWide(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t ch : s) out.push_back(static_cast<wchar_t>(towlower(ch)));
    return out;
}

std::wstring GetKnownFolderAppData() {
    wchar_t path[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path))) {
        return std::wstring(path);
    }
    return L".";
}

std::wstring GetKnownFolderStartup() {
    wchar_t path[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_STARTUP, nullptr, SHGFP_TYPE_CURRENT, path))) {
        return std::wstring(path);
    }
    return GetKnownFolderAppData() + L"\\Microsoft\\Windows\\Start Menu\\Programs\\Startup";
}

bool IsShellExcluded(const std::wstring& lower) {
    static const wchar_t* kShellExcluded[] = {
        L"searchhost.exe",
        L"startmenuexperiencehost.exe",
        L"shellexperiencehost.exe",
        L"lockapp.exe"
    };
    for (const wchar_t* item : kShellExcluded) {
        if (lower == item) return true;
    }
    return false;
}

std::wstring ReadIniString(const std::wstring& path, const wchar_t* section,
                           const wchar_t* key, const wchar_t* defVal) {
    std::vector<wchar_t> buf(4096, L'\0');
    for (;;) {
        DWORD n = GetPrivateProfileStringW(section, key, defVal, buf.data(),
                                           static_cast<DWORD>(buf.size()), path.c_str());
        if (n < buf.size() - 2) {
            return std::wstring(buf.data(), n);
        }
        buf.resize(buf.size() * 2);
        if (buf.size() > 65536) return std::wstring(buf.data(), n);
    }
}

} // namespace

std::wstring Settings::ConfigDir() {
    return GetKnownFolderAppData() + L"\\HanEngAutoConverter";
}

std::wstring Settings::ConfigPath() {
    return ConfigDir() + L"\\settings.ini";
}

std::wstring Settings::StartupLnkPath() {
    return GetKnownFolderStartup() + L"\\HanEngConverter.lnk";
}

const std::vector<std::wstring>& Settings::DefaultExcludedApps() {
    static const std::vector<std::wstring> kDefaults = {
        L"WindowsTerminal.exe", L"cmd.exe", L"powershell.exe", L"pwsh.exe",
        L"Code.exe", L"Cursor.exe", L"devenv.exe", L"idea64.exe",
        L"pycharm64.exe", L"webstorm64.exe", L"Antigravity.exe",
        L"wezterm-gui.exe", L"alacritty.exe", L"mintty.exe"
    };
    return kDefaults;
}

void Settings::Load() {
    std::wstring path = ConfigPath();
    bool firstRun = (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES);

    EnableEngToKor = (GetPrivateProfileIntW(L"General", L"EnableEngToKor", 1, path.c_str()) != 0);
    EnableKorToEng = (GetPrivateProfileIntW(L"General", L"EnableKorToEng", 1, path.c_str()) != 0);
    EnableAutoKoreanStart = (GetPrivateProfileIntW(L"General", L"EnableAutoKoreanStart", 1, path.c_str()) != 0);

    std::wstring rawList = ReadIniString(path, L"AutoKoreanStart", L"ExcludedApps", L"__MISSING__");
    if (rawList == L"__MISSING__") {
        SetExcludedList(DefaultExcludedApps());
        if (firstRun) Save();
    } else {
        std::vector<std::wstring> items;
        std::size_t pos = 0;
        while (pos <= rawList.size()) {
            std::size_t comma = rawList.find(L',', pos);
            std::wstring part = (comma == std::wstring::npos) ? rawList.substr(pos)
                                                              : rawList.substr(pos, comma - pos);
            std::wstring clean = TrimWide(part);
            if (!clean.empty()) items.push_back(std::move(clean));
            if (comma == std::wstring::npos) break;
            pos = comma + 1;
        }
        SetExcludedList(items);
    }
}

void Settings::SetExcludedList(const std::vector<std::wstring>& arr) {
    ExcludedApps.clear();
    ExcludedMap_.clear();
    for (const auto& item : arr) {
        std::wstring clean = TrimWide(item);
        if (clean.empty()) continue;
        std::wstring lower = ToLowerWide(clean);
        if (ExcludedMap_.insert(lower).second) {
            ExcludedApps.push_back(std::move(clean));
        }
    }
}

bool Settings::IsExcludedExe(const std::wstring& exeName) {
    std::wstring lower = ToLowerWide(TrimWide(exeName));
    return IsShellExcluded(lower) || ExcludedMap_.count(lower) > 0;
}

void Settings::Save() {
    std::wstring dir = ConfigDir();
    CreateDirectoryW(dir.c_str(), nullptr);

    std::wstring path = ConfigPath();
    BOOL ok = TRUE;
    ok &= WritePrivateProfileStringW(L"General", L"EnableEngToKor", EnableEngToKor ? L"1" : L"0", path.c_str());
    ok &= WritePrivateProfileStringW(L"General", L"EnableKorToEng", EnableKorToEng ? L"1" : L"0", path.c_str());
    ok &= WritePrivateProfileStringW(L"General", L"EnableAutoKoreanStart", EnableAutoKoreanStart ? L"1" : L"0", path.c_str());

    std::wstring joined;
    for (std::size_t i = 0; i < ExcludedApps.size(); ++i) {
        if (i > 0) joined.push_back(L',');
        joined += ExcludedApps[i];
    }
    ok &= WritePrivateProfileStringW(L"AutoKoreanStart", L"ExcludedApps", joined.c_str(), path.c_str());

    if (!ok) {
        MessageBoxW(nullptr, L"설정을 저장하는 중 오류가 발생했습니다.", APP_NAME, MB_ICONERROR | MB_OK);
    }
}

bool Settings::IsStartupEnabled() {
    std::wstring lnk = StartupLnkPath();
    DWORD attr = GetFileAttributesW(lnk.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

bool Settings::SetStartupEnabled(bool enable, HWND ownerWnd) {
    std::wstring lnkPath = StartupLnkPath();
    if (!enable) {
        if (IsStartupEnabled() && !DeleteFileW(lnkPath.c_str())) {
            MessageBoxW(ownerWnd, L"시작프로그램 바로가기를 삭제할 수 없습니다.", APP_NAME, MB_ICONERROR | MB_OK);
            return false;
        }
        return true;
    }

    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) {
        MessageBoxW(ownerWnd, L"실행 파일 경로를 가져올 수 없습니다.", APP_NAME, MB_ICONERROR | MB_OK);
        return false;
    }

    std::wstring workDir(exePath);
    std::size_t slash = workDir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) workDir.resize(slash);

    HRESULT hrInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool didInit = SUCCEEDED(hrInit);
    bool success = false;

    IShellLinkW* psl = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                  reinterpret_cast<void**>(&psl));
    if (SUCCEEDED(hr) && psl) {
        psl->SetPath(exePath);
        psl->SetWorkingDirectory(workDir.c_str());
        psl->SetDescription(APP_NAME);

        IPersistFile* ppf = nullptr;
        hr = psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf));
        if (SUCCEEDED(hr) && ppf) {
            hr = ppf->Save(lnkPath.c_str(), TRUE);
            success = SUCCEEDED(hr);
            ppf->Release();
        }
        psl->Release();
    }

    if (didInit) CoUninitialize();

    if (!success) {
        MessageBoxW(ownerWnd, L"시작프로그램 설정 중 오류가 발생했습니다.", APP_NAME, MB_ICONERROR | MB_OK);
    }
    return success;
}

} // namespace haneng
