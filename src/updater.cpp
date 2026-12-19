#include "updater.h"

#include "hangul_core.h"
#include "settings.h"

#include <shellapi.h>
#include <winhttp.h>

#include <string>

namespace haneng {
namespace {

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<std::size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

bool ExtractTagName(const std::string& json, std::string& outTag) {
    std::size_t keyPos = json.find("\"tag_name\"");
    if (keyPos == std::string::npos) return false;
    std::size_t colonPos = json.find(':', keyPos + 10);
    if (colonPos == std::string::npos) return false;
    std::size_t q1 = json.find('"', colonPos + 1);
    if (q1 == std::string::npos) return false;
    std::size_t q2 = json.find('"', q1 + 1);
    if (q2 == std::string::npos || q2 <= q1 + 1) return false;
    outTag = json.substr(q1 + 1, q2 - q1 - 1);
    return true;
}

} // namespace

void CheckForUpdates(HWND ownerWnd) {
    std::wstring userAgent = std::wstring(L"HanEngAutoConverter/") + Settings::APP_VERSION;
    std::wstring path = std::wstring(L"/repos/") + Settings::GITHUB_REPO + L"/releases/latest";

    HINTERNET hSession = WinHttpOpen(userAgent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        MessageBoxW(ownerWnd, L"업데이트 확인 중 네트워크 세션을 열 수 없습니다.", L"HanEng Auto Converter", MB_ICONWARNING | MB_OK);
        return;
    }

    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 5000);

    HINTERNET hConnect = WinHttpConnect(hSession, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        MessageBoxW(ownerWnd, L"GitHub API 서버에 연결할 수 없습니다.", L"HanEng Auto Converter", MB_ICONWARNING | MB_OK);
        return;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        MessageBoxW(ownerWnd, L"업데이트 확인 요청을 생성할 수 없습니다.", L"HanEng Auto Converter", MB_ICONWARNING | MB_OK);
        return;
    }

    const wchar_t* headers = L"Accept: application/vnd.github+json\r\n";
    BOOL ok = WinHttpSendRequest(hRequest, headers, static_cast<DWORD>(-1L),
                                 WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
              && WinHttpReceiveResponse(hRequest, nullptr);

    if (!ok) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        MessageBoxW(ownerWnd, L"업데이트를 확인하는 중 네트워크 오류가 발생했습니다.",
                    Settings::APP_NAME, MB_ICONWARNING | MB_OK);
        return;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

    if (statusCode == 404) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        MessageBoxW(ownerWnd, L"아직 GitHub에 게시된 릴리스가 없습니다.", Settings::APP_NAME, MB_ICONINFORMATION | MB_OK);
        return;
    }
    if (statusCode != 200) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        std::wstring msg = L"업데이트 확인에 실패했습니다. (HTTP " + std::to_wstring(statusCode) + L")";
        MessageBoxW(ownerWnd, msg.c_str(), Settings::APP_NAME, MB_ICONWARNING | MB_OK);
        return;
    }

    std::string body;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &available) || available == 0)
            break;
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, chunk.data(), available, &read) || read == 0)
            break;
        chunk.resize(read);
        body += chunk;
        if (body.size() > 1024 * 1024) break;
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    std::string latestTag;
    if (!ExtractTagName(body, latestTag)) {
        MessageBoxW(ownerWnd, L"릴리스 버전 정보를 파싱할 수 없습니다.", Settings::APP_NAME, MB_ICONWARNING | MB_OK);
        return;
    }

    std::wstring latestTagW = Utf8ToWide(latestTag);
    if (CompareSemVer(latestTag, Settings::APP_VERSION_A) > 0) {
        std::wstring msg = std::wstring(L"새 버전이 있습니다!\n\n현재 버전: v") + Settings::APP_VERSION
                           + L"\n최신 버전: " + latestTagW
                           + L"\n\n다운로드 페이지를 열까요?";
        int res = MessageBoxW(ownerWnd, msg.c_str(), L"HanEng Auto Converter 업데이트",
                              MB_YESNO | MB_ICONINFORMATION);
        if (res == IDYES) {
            std::wstring url = std::wstring(L"https://github.com/") + Settings::GITHUB_REPO
                               + L"/releases/tag/" + latestTagW;
            ShellExecuteW(ownerWnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    } else {
        std::wstring msg = std::wstring(L"현재 최신 버전(v") + Settings::APP_VERSION + L")을 사용 중입니다.";
        MessageBoxW(ownerWnd, msg.c_str(), L"HanEng Auto Converter 업데이트", MB_ICONINFORMATION | MB_OK);
    }
}

} // namespace haneng
