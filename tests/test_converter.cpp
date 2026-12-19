#include "../src/hangul_core.h"

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

using namespace haneng;

namespace {

int g_passed = 0;
int g_failed = 0;

void AssertEqW(const char* name, const std::wstring& actual, const std::wstring& expected) {
    if (actual == expected) {
        ++g_passed;
    } else {
        ++g_failed;
        std::fprintf(stderr, "FAIL [%s]: wide string mismatch (actual len=%zu, expected len=%zu)\n",
                     name, actual.size(), expected.size());
    }
}

void AssertEqS(const char* name, const std::string& actual, const std::string& expected) {
    if (actual == expected) {
        ++g_passed;
    } else {
        ++g_failed;
        std::fprintf(stderr, "FAIL [%s]: expected='%s' actual='%s'\n", name, expected.c_str(), actual.c_str());
    }
}

void AssertEqI(const char* name, int actual, int expected) {
    if (actual == expected) {
        ++g_passed;
    } else {
        ++g_failed;
        std::fprintf(stderr, "FAIL [%s]: expected=%d actual=%d\n", name, expected, actual);
    }
}

void AssertEqC(const char* name, char actual, char expected) {
    if (actual == expected) {
        ++g_passed;
    } else {
        ++g_failed;
        std::fprintf(stderr, "FAIL [%s]: expected=0x%02X actual=0x%02X\n",
                     name, static_cast<unsigned char>(expected), static_cast<unsigned char>(actual));
    }
}

void AssertEngToKor(const std::string& input, bool expectedShould, const std::wstring& expectedKor = L"") {
    std::wstring conv;
    bool actualShould = ShouldConvertEngToKor(input, conv);
    if (actualShould != expectedShould) {
        ++g_failed;
        std::fprintf(stderr, "FAIL EngToKor('%s'): expected=%d actual=%d\n",
                     input.c_str(), expectedShould ? 1 : 0, actualShould ? 1 : 0);
        return;
    }
    if (expectedShould && conv != expectedKor) {
        ++g_failed;
        std::fprintf(stderr, "FAIL EngToKorConvert('%s'): mismatch\n", input.c_str());
        return;
    }
    ++g_passed;
}

KorImeTracker FeedTracker(const std::string& str) {
    KorImeTracker t;
    for (char ch : str) t.FeedChar(ch);
    return t;
}

void AssertKorToEng(const std::string& input, bool expectedShould,
                    const std::string& expectedRaw = "", std::size_t expectedScreenLen = 0) {
    KorImeTracker t = FeedTracker(input);
    std::string rawOut;
    std::size_t screenLenOut = 0;
    bool actualShould = ShouldConvertKorToEng(t, rawOut, screenLenOut);
    if (actualShould != expectedShould) {
        ++g_failed;
        std::fprintf(stderr, "FAIL KorToEng('%s'): expected=%d actual=%d\n",
                     input.c_str(), expectedShould ? 1 : 0, actualShould ? 1 : 0);
        return;
    }
    if (expectedShould) {
        if (rawOut != expectedRaw) {
            ++g_failed;
            std::fprintf(stderr, "FAIL KorToEngRaw('%s'): expected='%s' actual='%s'\n",
                         input.c_str(), expectedRaw.c_str(), rawOut.c_str());
            return;
        }
        if (screenLenOut != expectedScreenLen) {
            ++g_failed;
            std::fprintf(stderr, "FAIL KorToEngLen('%s'): expected=%zu actual=%zu\n",
                         input.c_str(), expectedScreenLen, screenLenOut);
            return;
        }
    }
    ++g_passed;
}

} // namespace

int main() {
    // --- 1. EngToKor unit tests ---
    AssertEqW("hello-kor", EngToKor("dkssudgktpdy"), L"안녕하세요");
    AssertEqW("thankyou", EngToKor("rkatkgkqslek"), L"감사합니다");
    AssertEqW("compound-final-split", EngToKor("ekfrl"), L"달기");
    AssertEqW("compound-final-stay", EngToKor("rkqtdjqtsms ekfrrkfql"), L"값없는 닭갈비");
    AssertEqW("double-consonants", EngToKor("skfTl"), L"날씨");
    AssertEqW("double-vowel-ye", EngToKor("dPwjf"), L"예절");
    AssertEqW("double-cons-pp", EngToKor("Qkfmrp"), L"빠르게");
    AssertEqW("double-cons-ss-jong", EngToKor("dkTld"), L"아씽");
    AssertEqW("double-cons-jj", EngToKor("Wkwkdaus"), L"짜장면");
    AssertEqW("double-cons-tt", EngToKor("Ektl"), L"따시");
    AssertEqW("complex-jong-split", EngToKor("aktdlTrp"), L"맛있게");
    AssertEqW("complex-jong-bs", EngToKor("djqtdj"), L"없어");
    AssertEqW("complex-jong-lg", EngToKor("dlfrdj"), L"읽어");
    AssertEqW("double-g-not-kk", EngToKor("rkrrk"), L"각가");
    AssertEqW("double-cons-kk-jong", EngToKor("dkRkl"), L"아까ㅣ");
    AssertEqW("compound-vowel-wa", EngToKor("dhk"), L"와");
    AssertEqW("compound-vowel-wo", EngToKor("dnj"), L"워");
    AssertEqW("compound-vowel-ui", EngToKor("dml"), L"의");
    AssertEqW("mixed-punct", EngToKor("dkssud, gktpdy!"), L"안녕, 하세요!");
    AssertEqW("capslock-upper", EngToKor("DKSSUD"), L"안녕");

    // --- 2. ShouldConvertEngToKor tests ---
    AssertEngToKor("dkssud", true, L"안녕");
    AssertEngToKor("dkssudgktpdy", true, L"안녕하세요");
    AssertEngToKor("dkssud gktpdy", true, L"안녕 하세요");
    AssertEngToKor("dkssud, gktpdy!", true, L"안녕, 하세요!");
    AssertEngToKor("rkatkgkqslek", true, L"감사합니다");
    AssertEngToKor("tkfkdgo", true, L"사랑해");
    AssertEngToKor("skfTl", true, L"날씨");
    AssertEngToKor("zzz", true, L"ㅋㅋㅋ");
    AssertEngToKor("gg", true, L"ㅎㅎ");
    AssertEngToKor("bbb", true, L"ㅠㅠㅠ");
    AssertEngToKor("dd", true, L"ㅇㅇ");
    AssertEngToKor("zzz dkssud", true, L"ㅋㅋㅋ 안녕");
    AssertEngToKor("DKSSUD", true, L"안녕");

    AssertEngToKor("", false);
    AssertEngToKor(" ", false);
    AssertEngToKor("a", false);
    AssertEngToKor("g", false);
    AssertEngToKor("z", false);
    AssertEngToKor("hello", false);
    AssertEngToKor("test", false);
    AssertEngToKor("API", false);
    AssertEngToKor("python", false);
    AssertEngToKor("code", false);
    AssertEngToKor("word", false);
    AssertEngToKor("give", false);
    AssertEngToKor("docker", false);
    AssertEngToKor("the", false);
    AssertEngToKor("for", false);
    AssertEngToKor("git", false);
    AssertEngToKor("with", false);
    AssertEngToKor("work", false);
    AssertEngToKor("world", false);
    AssertEngToKor("check", false);
    AssertEngToKor("slack", false);
    AssertEngToKor("sorry", false);
    AssertEngToKor("go", false);
    AssertEngToKor("so", false);
    AssertEngToKor("to", false);
    AssertEngToKor("do", false);
    AssertEngToKor("GIT", false);
    AssertEngToKor("XML", false);
    AssertEngToKor("DNS", false);

    // --- 3. MapRawKeyToAscii tests ---
    AssertEqC("map-a-lower", MapRawKeyToAscii('A', false, false, true), 'a');
    AssertEqC("map-a-shift", MapRawKeyToAscii('A', true, false, true), 'A');
    AssertEqC("map-a-caps", MapRawKeyToAscii('A', false, true, true), 'A');
    AssertEqC("map-a-shift-caps", MapRawKeyToAscii('A', true, true, true), 'a');
    AssertEqC("map-z-lower", MapRawKeyToAscii('Z', false, false, true), 'z');
    AssertEqC("map-0-plain", MapRawKeyToAscii('0', false, false, true), '0');
    AssertEqC("map-1-shift", MapRawKeyToAscii('1', true, false, true), '!');
    AssertEqC("map-2-shift", MapRawKeyToAscii('2', true, false, true), '@');
    AssertEqC("map-space", MapRawKeyToAscii(0x20, false, false, true), ' ');
    AssertEqC("map-minus", MapRawKeyToAscii(0xBD, false, false, true), '-');
    AssertEqC("map-underscore", MapRawKeyToAscii(0xBD, true, false, true), '_');
    AssertEqC("map-comma", MapRawKeyToAscii(0xBC, false, false, true), ',');
    AssertEqC("map-period", MapRawKeyToAscii(0xBE, false, false, true), '.');
    AssertEqC("map-slash", MapRawKeyToAscii(0xBF, false, false, true), '/');
    AssertEqC("map-question", MapRawKeyToAscii(0xBF, true, false, true), '?');
    AssertEqC("map-colon", MapRawKeyToAscii(0xBA, true, false, true), ':');
    AssertEqC("map-apostrophe", MapRawKeyToAscii(0xDE, false, false, true), '\'');
    AssertEqC("map-quote", MapRawKeyToAscii(0xDE, true, false, true), '"');
    AssertEqC("map-numpad5-on", MapRawKeyToAscii(0x65, false, false, true), '5');
    AssertEqC("map-numpad5-off", MapRawKeyToAscii(0x65, false, false, false), '\0');
    AssertEqC("map-f1-none", MapRawKeyToAscii(0x70, false, false, true), '\0');

    // --- 4. KorImeTracker composition and backspace tests ---
    KorImeTracker t1 = FeedTracker("hello");
    AssertEqW("tracker-hello-screen", t1.GetScreenText(), L"ㅗ디ㅣㅐ");
    AssertEqI("tracker-hello-len", static_cast<int>(t1.GetScreenLen()), 4);
    AssertEqS("tracker-hello-raw", t1.GetRawText(), "hello");

    KorImeTracker t2 = FeedTracker("google");
    AssertEqW("tracker-google-screen", t2.GetScreenText(), L"해ㅐ힏");
    AssertEqI("tracker-google-len", static_cast<int>(t2.GetScreenLen()), 3);

    KorImeTracker t3 = FeedTracker("git");
    AssertEqW("tracker-git-screen", t3.GetScreenText(), L"햣");
    AssertEqI("tracker-git-len", static_cast<int>(t3.GetScreenLen()), 1);

    KorImeTracker t4 = FeedTracker("python");
    AssertEqW("tracker-python-screen", t4.GetScreenText(), L"ㅔㅛ쇄ㅜ");
    AssertEqI("tracker-python-len", static_cast<int>(t4.GetScreenLen()), 4);

    KorImeTracker t5 = FeedTracker("hello world");
    AssertEqW("tracker-hw-screen", t5.GetScreenText(), L"ㅗ디ㅣㅐ 재깅");
    AssertEqI("tracker-hw-len", static_cast<int>(t5.GetScreenLen()), 7);

    KorImeTracker tBs1 = FeedTracker("dhk");
    tBs1.Backspace();
    AssertEqW("tracker-bs-wa", tBs1.GetScreenText(), L"오");
    AssertEqS("tracker-bs-wa-raw", tBs1.GetRawText(), "dh");

    KorImeTracker tBs2 = FeedTracker("ekfr");
    tBs2.Backspace();
    AssertEqW("tracker-bs-dak", tBs2.GetScreenText(), L"달");
    AssertEqS("tracker-bs-dak-raw", tBs2.GetRawText(), "ekf");

    KorImeTracker tBs3 = FeedTracker("ekfrl");
    tBs3.Backspace();
    AssertEqW("tracker-bs-dalgi", tBs3.GetScreenText(), L"달ㄱ");
    AssertEqI("tracker-bs-dalgi-len", static_cast<int>(tBs3.GetScreenLen()), 2);
    AssertEqS("tracker-bs-dalgi-raw", tBs3.GetRawText(), "ekfr");

    KorImeTracker tBs4 = FeedTracker("dk ");
    tBs4.Backspace();
    tBs4.FeedChar('s');
    AssertEqW("tracker-bs-space-nomerge", tBs4.GetScreenText(), L"아ㄴ");
    AssertEqI("tracker-bs-space-len", static_cast<int>(tBs4.GetScreenLen()), 2);
    AssertEqS("tracker-bs-space-raw", tBs4.GetRawText(), "dks");

    // --- 5. ShouldConvertKorToEng tests ---
    AssertKorToEng("hello", true, "hello", 4);
    AssertKorToEng("google", true, "google", 3);
    AssertKorToEng("python", true, "python", 4);
    AssertKorToEng("test", true, "test", 4);
    AssertKorToEng("git", true, "git", 1);
    AssertKorToEng("check", true, "check", 2);
    AssertKorToEng("world", true, "world", 2);
    AssertKorToEng("hello world", true, "hello world", 7);
    AssertKorToEng("git push", true, "git push", 5);
    AssertKorToEng("npm run dev", true, "npm run dev", 10);
    AssertKorToEng("https://google.com", true, "https://google.com", 12);
    AssertKorToEng("foo_bar", true, "foo_bar", 6);

    AssertKorToEng("dkssudgktpdy", false);
    AssertKorToEng("rkatkgkqslek", false);
    AssertKorToEng("zzz", false);
    AssertKorToEng("gg", false);
    AssertKorToEng("bbb", false);
    AssertKorToEng("dd", false);
    AssertKorToEng("rt", false);
    AssertKorToEng("wt", false);
    AssertKorToEng("so", false);
    AssertKorToEng("go", false);
    AssertKorToEng("to", false);
    AssertKorToEng("do", false);
    AssertKorToEng("dns", false);
    AssertKorToEng("tls", false);
    AssertKorToEng("a", false);
    AssertKorToEng("d", false);
    AssertKorToEng("g", false);
    AssertKorToEng("12345", false);

    // --- 6. CompareSemVer tests ---
    AssertEqI("semver-gt-patch", CompareSemVer("1.0.1", "1.0.0"), 1);
    AssertEqI("semver-gt-minor-v", CompareSemVer("v1.2.0", "1.1.9"), 1);
    AssertEqI("semver-eq-v", CompareSemVer("1.0.0", "v1.0.0"), 0);
    AssertEqI("semver-gt-10-vs-2", CompareSemVer("1.10.0", "1.2.0"), 1);
    AssertEqI("semver-prerelease-eq", CompareSemVer("1.0.0-beta.1", "1.0.0"), 0);

    // --- 7. Bidirectional mutual exclusivity tests ---
    const std::vector<std::string> mutualSamples = {
        "dkssud", "dkssudgktpdy", "zzz", "gg", "hello", "google", "git",
        "check", "world", "git push", "https://google.com", "go", "so", "to", "do", "dns", "tls"
    };
    for (const auto& sample : mutualSamples) {
        std::wstring convEng;
        bool isEng2Kor = ShouldConvertEngToKor(sample, convEng);
        KorImeTracker tMut = FeedTracker(sample);
        std::string mutRaw;
        std::size_t mutLen = 0;
        bool isKor2Eng = ShouldConvertKorToEng(tMut, mutRaw, mutLen);
        AssertEqI(("mutex-" + sample).c_str(), (isEng2Kor && isKor2Eng) ? 1 : 0, 0);
    }

    std::printf("PASSED=%d FAILED=%d\n", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
