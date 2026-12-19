#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace haneng {

// Pure static US-QWERTY virtual-key to ASCII mapper (zero ToUnicodeEx calls)
char MapRawKeyToAscii(uint16_t vkey, bool shift, bool capsLock, bool numLock);

// Converts 2-beolsik ASCII keystrokes to composed Hangul (UTF-16)
std::wstring EngToKor(const std::string& text);

// Validation helpers for Eng -> Kor
bool IsValidKoreanToken(const std::string& rawToken);
bool IsValidKoreanSequence(const std::string& buf);
bool ShouldConvertEngToKor(const std::string& rawBuf, std::wstring& converted);

// Tracks Korean 2-beolsik IME composition and screen length accurately
class KorImeTracker {
public:
    void Reset();
    void FeedChar(char ch);
    void Backspace();

    std::string GetRawText() const;
    std::wstring GetScreenText() const;
    std::size_t GetScreenLen() const;

    void TrimLeadingSpaces();
    void LimitLength(std::size_t maxChars = 100);

private:
    struct Chunk {
        std::string raw;
        std::wstring text;
    };

    std::string ActiveRaw() const;
    std::wstring ComposeActive() const;
    void CommitActive();

    std::vector<Chunk> committedChunks_;
    wchar_t c_ = 0;
    std::string cRaw_;
    wchar_t v_ = 0;
    std::string vRaw_;
    wchar_t j_ = 0;
    std::string jRaw_;
};

// Validation helpers for Kor -> Eng
bool HasLoneJamo(const std::wstring& korText);
bool IsAllSameChar(const std::string& str);
bool IsMistypedEnglishToken(const std::string& rawToken);
bool ShouldConvertKorToEng(KorImeTracker& tracker, std::string& rawOut, std::size_t& screenLenOut);

// Semantic version comparison: returns 1 if v1 > v2, -1 if v1 < v2, 0 if equal
int CompareSemVer(const std::string& v1, const std::string& v2);

} // namespace haneng
