#include "hangul_core.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <string_view>

namespace haneng {
namespace {

constexpr char ToLowerAscii(char ch) {
    return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch + ('a' - 'A')) : ch;
}

constexpr bool IsAlphaAscii(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

constexpr bool IsDigitAscii(char ch) {
    return ch >= '0' && ch <= '9';
}

std::string ToLowerString(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char ch : s) out.push_back(ToLowerAscii(ch));
    return out;
}

std::string TrimAscii(std::string_view s) {
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
        ++start;
    std::size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
        --end;
    return std::string(s.substr(start, end - start));
}

std::string LTrimAscii(std::string_view s) {
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
        ++start;
    return std::string(s.substr(start));
}

std::vector<std::string_view> SplitSpaces(std::string_view s) {
    std::vector<std::string_view> parts;
    std::size_t pos = 0;
    while (pos <= s.size()) {
        std::size_t next = s.find(' ', pos);
        if (next == std::string_view::npos) {
            parts.push_back(s.substr(pos));
            break;
        }
        parts.push_back(s.substr(pos, next - pos));
        pos = next + 1;
    }
    return parts;
}

constexpr bool IsEndPunct(char ch) {
    return ch == ',' || ch == '.' || ch == '?' || ch == '!';
}

constexpr bool IsTokenEdgePunct(char ch) {
    return ch == ',' || ch == '.' || ch == '?' || ch == '!' ||
           ch == '(' || ch == ')' || ch == '[' || ch == ']' ||
           ch == '{' || ch == '}' || ch == '"' || ch == '\'' ||
           ch == ';' || ch == ':';
}

constexpr bool IsNonWordSymbol(char ch) {
    return IsDigitAscii(ch) || IsTokenEdgePunct(ch) ||
           ch == '-' || ch == '_' || ch == '/' || ch == '@';
}

constexpr bool IsAllAlpha(std::string_view s) {
    if (s.empty()) return false;
    for (char ch : s) {
        if (!IsAlphaAscii(ch)) return false;
    }
    return true;
}

constexpr bool IsAllEndPunct(std::string_view s) {
    if (s.empty()) return false;
    for (char ch : s) {
        if (!IsEndPunct(ch)) return false;
    }
    return true;
}

constexpr bool IsAllNonWordSymbols(std::string_view s) {
    if (s.empty()) return false;
    for (char ch : s) {
        if (!IsNonWordSymbol(ch)) return false;
    }
    return true;
}

constexpr bool IsChatJamoKey(char lowerCh) {
    return lowerCh == 'z' || lowerCh == 'g' || lowerCh == 'b' ||
           lowerCh == 'n' || lowerCh == 'd';
}

// 2-beolsik KEY_MAP (exact parity with HangulData.KEY_MAP)
constexpr wchar_t LookupKeyMap(char ch) {
    switch (ch) {
        case 'r': return L'ㄱ'; case 'R': return L'ㄲ';
        case 's': case 'S': return L'ㄴ';
        case 'e': return L'ㄷ'; case 'E': return L'ㄸ';
        case 'f': case 'F': return L'ㄹ';
        case 'a': case 'A': return L'ㅁ';
        case 'q': return L'ㅂ'; case 'Q': return L'ㅃ';
        case 't': return L'ㅅ'; case 'T': return L'ㅆ';
        case 'd': case 'D': return L'ㅇ';
        case 'w': return L'ㅈ'; case 'W': return L'ㅉ';
        case 'c': case 'C': return L'ㅊ';
        case 'z': case 'Z': return L'ㅋ';
        case 'x': case 'X': return L'ㅌ';
        case 'v': case 'V': return L'ㅍ';
        case 'g': case 'G': return L'ㅎ';
        case 'k': case 'K': return L'ㅏ';
        case 'o': return L'ㅐ'; case 'O': return L'ㅒ';
        case 'i': case 'I': return L'ㅑ';
        case 'j': case 'J': return L'ㅓ';
        case 'p': return L'ㅔ'; case 'P': return L'ㅖ';
        case 'u': case 'U': return L'ㅕ';
        case 'h': case 'H': return L'ㅗ';
        case 'y': case 'Y': return L'ㅛ';
        case 'n': case 'N': return L'ㅜ';
        case 'b': case 'B': return L'ㅠ';
        case 'm': case 'M': return L'ㅡ';
        case 'l': case 'L': return L'ㅣ';
        default: return 0;
    }
}

constexpr int LookupCho(wchar_t k) {
    switch (k) {
        case L'ㄱ': return 0;  case L'ㄲ': return 1;  case L'ㄴ': return 2;
        case L'ㄷ': return 3;  case L'ㄸ': return 4;  case L'ㄹ': return 5;
        case L'ㅁ': return 6;  case L'ㅂ': return 7;  case L'ㅃ': return 8;
        case L'ㅅ': return 9;  case L'ㅆ': return 10; case L'ㅇ': return 11;
        case L'ㅈ': return 12; case L'ㅉ': return 13; case L'ㅊ': return 14;
        case L'ㅋ': return 15; case L'ㅌ': return 16; case L'ㅍ': return 17;
        case L'ㅎ': return 18;
        default: return -1;
    }
}

constexpr int LookupJung(wchar_t k) {
    switch (k) {
        case L'ㅏ': return 0;  case L'ㅐ': return 1;  case L'ㅑ': return 2;
        case L'ㅒ': return 3;  case L'ㅓ': return 4;  case L'ㅔ': return 5;
        case L'ㅕ': return 6;  case L'ㅖ': return 7;  case L'ㅗ': return 8;
        case L'ㅘ': return 9;  case L'ㅙ': return 10; case L'ㅚ': return 11;
        case L'ㅛ': return 12; case L'ㅜ': return 13; case L'ㅝ': return 14;
        case L'ㅞ': return 15; case L'ㅟ': return 16; case L'ㅠ': return 17;
        case L'ㅡ': return 18; case L'ㅢ': return 19; case L'ㅣ': return 20;
        default: return -1;
    }
}

constexpr int LookupJong(wchar_t k) {
    switch (k) {
        case 0:     return 0;
        case L'ㄱ': return 1;  case L'ㄲ': return 2;  case L'ㄳ': return 3;
        case L'ㄴ': return 4;  case L'ㄵ': return 5;  case L'ㄶ': return 6;
        case L'ㄷ': return 7;  case L'ㄹ': return 8;  case L'ㄺ': return 9;
        case L'ㄻ': return 10; case L'ㄼ': return 11; case L'ㄽ': return 12;
        case L'ㄾ': return 13; case L'ㄿ': return 14; case L'ㅀ': return 15;
        case L'ㅁ': return 16; case L'ㅂ': return 17; case L'ㅄ': return 18;
        case L'ㅅ': return 19; case L'ㅆ': return 20; case L'ㅇ': return 21;
        case L'ㅈ': return 22; case L'ㅊ': return 23; case L'ㅋ': return 24;
        case L'ㅌ': return 25; case L'ㅍ': return 26; case L'ㅎ': return 27;
        default: return -1;
    }
}

constexpr wchar_t CombineVowel(wchar_t a, wchar_t b) {
    if (a == L'ㅗ' && b == L'ㅏ') return L'ㅘ';
    if (a == L'ㅗ' && b == L'ㅐ') return L'ㅙ';
    if (a == L'ㅗ' && b == L'ㅣ') return L'ㅚ';
    if (a == L'ㅜ' && b == L'ㅓ') return L'ㅝ';
    if (a == L'ㅜ' && b == L'ㅔ') return L'ㅞ';
    if (a == L'ㅜ' && b == L'ㅣ') return L'ㅟ';
    if (a == L'ㅡ' && b == L'ㅣ') return L'ㅢ';
    return 0;
}

constexpr wchar_t CombineJong(wchar_t a, wchar_t b) {
    if (a == L'ㄱ' && b == L'ㅅ') return L'ㄳ';
    if (a == L'ㄴ' && b == L'ㅈ') return L'ㄵ';
    if (a == L'ㄴ' && b == L'ㅎ') return L'ㄶ';
    if (a == L'ㄹ' && b == L'ㄱ') return L'ㄺ';
    if (a == L'ㄹ' && b == L'ㅁ') return L'ㄻ';
    if (a == L'ㄹ' && b == L'ㅂ') return L'ㄼ';
    if (a == L'ㄹ' && b == L'ㅅ') return L'ㄽ';
    if (a == L'ㄹ' && b == L'ㅌ') return L'ㄾ';
    if (a == L'ㄹ' && b == L'ㅍ') return L'ㄿ';
    if (a == L'ㄹ' && b == L'ㅎ') return L'ㅀ';
    if (a == L'ㅂ' && b == L'ㅅ') return L'ㅄ';
    return 0;
}

struct JamoPair {
    wchar_t first;
    wchar_t second;
};

constexpr bool SplitJong(wchar_t j, JamoPair& out) {
    switch (j) {
        case L'ㄳ': out = {L'ㄱ', L'ㅅ'}; return true;
        case L'ㄵ': out = {L'ㄴ', L'ㅈ'}; return true;
        case L'ㄶ': out = {L'ㄴ', L'ㅎ'}; return true;
        case L'ㄺ': out = {L'ㄹ', L'ㄱ'}; return true;
        case L'ㄻ': out = {L'ㄹ', L'ㅁ'}; return true;
        case L'ㄼ': out = {L'ㄹ', L'ㅂ'}; return true;
        case L'ㄽ': out = {L'ㄹ', L'ㅅ'}; return true;
        case L'ㄾ': out = {L'ㄹ', L'ㅌ'}; return true;
        case L'ㄿ': out = {L'ㄹ', L'ㅍ'}; return true;
        case L'ㅀ': out = {L'ㄹ', L'ㅎ'}; return true;
        case L'ㅄ': out = {L'ㅂ', L'ㅅ'}; return true;
        default: return false;
    }
}

constexpr wchar_t ComposeSyllable(wchar_t c, wchar_t v, wchar_t j) {
    int ci = LookupCho(c);
    int vi = LookupJung(v);
    int ji = LookupJong(j);
    return static_cast<wchar_t>(0xAC00 + (ci * 21 + vi) * 28 + ji);
}

// 42 words skipped during Eng -> Kor (exact parity with HangulData.EN_SKIP)
constexpr std::array<std::string_view, 42> kEnSkip = {
    "the", "to", "and", "for", "with", "do",
    "they", "she", "an", "their", "so", "who",
    "go", "when", "them", "than", "then", "also",
    "work", "world", "form", "dorm", "worm",
    "torn", "worn", "corn", "fork", "cork",
    "sort", "fort", "git", "fix", "sorry",
    "check", "slack", "sudo", "curl", "fish",
    "dns", "tls", "xml", "ai"
};

// 25 entries matching HangulData.EN_FORCE_KOR2ENG
constexpr std::array<std::string_view, 25> kEnForceKor2Eng = {
    "the", "for", "with", "they", "she", "their",
    "who", "when", "them", "than", "then", "also",
    "world", "form", "sort", "git", "fix", "sorry",
    "check", "slack", "sudo", "curl", "fish", "xml", "ai"
};

// 16 entries matching HangulData.KOR_SLANG_SKIP
constexpr std::array<std::string_view, 16> kKorSlangSkip = {
    "rt", "wt", "tr", "gd", "qd", "ss", "rr",
    "ee", "qq", "tt", "ww", "dd", "zz", "gg",
    "bb", "nn"
};

template <std::size_t N>
bool ContainsString(const std::array<std::string_view, N>& arr, std::string_view target) {
    for (std::string_view item : arr) {
        if (item == target) return true;
    }
    return false;
}

bool EqualsWideAscii(const std::wstring& w, std::string_view a) {
    if (w.size() != a.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (w[i] != static_cast<wchar_t>(static_cast<unsigned char>(a[i])))
            return false;
    }
    return true;
}

} // namespace

char MapRawKeyToAscii(uint16_t vkey, bool shift, bool capsLock, bool numLock) {
    if (vkey >= 'A' && vkey <= 'Z') {
        bool upper = shift ^ capsLock;
        return upper ? static_cast<char>(vkey) : static_cast<char>(vkey + 32);
    }
    if (vkey >= '0' && vkey <= '9') {
        if (!shift) return static_cast<char>(vkey);
        static constexpr char kShiftedDigits[10] = {')', '!', '@', '#', '$', '%', '^', '&', '*', '('};
        return kShiftedDigits[vkey - '0'];
    }
    if (vkey == 0x20) return ' ';          // VK_SPACE
    if (vkey == 0xBD) return shift ? '_' : '-';  // VK_OEM_MINUS
    if (vkey == 0xBB) return shift ? '+' : '=';  // VK_OEM_PLUS
    if (vkey == 0xBC) return shift ? '<' : ',';  // VK_OEM_COMMA
    if (vkey == 0xBE) return shift ? '>' : '.';  // VK_OEM_PERIOD
    if (vkey == 0xBF) return shift ? '?' : '/';  // VK_OEM_2
    if (vkey == 0xBA) return shift ? ':' : ';';  // VK_OEM_1
    if (vkey == 0xDE) return shift ? '"' : '\''; // VK_OEM_7
    if (vkey == 0xDB) return shift ? '{' : '[';  // VK_OEM_4
    if (vkey == 0xDD) return shift ? '}' : ']';  // VK_OEM_6
    if (vkey == 0xDC) return shift ? '|' : '\\'; // VK_OEM_5
    if (vkey == 0xC0) return shift ? '~' : '`';  // VK_OEM_3
    if (numLock && vkey >= 0x60 && vkey <= 0x69) { // VK_NUMPAD0..9
        return static_cast<char>('0' + (vkey - 0x60));
    }
    return '\0';
}

std::wstring EngToKor(const std::string& text) {
    std::wstring out;
    out.reserve(text.size());

    wchar_t c = 0, v = 0, j = 0;

    auto flush = [&]() {
        if (c != 0 && v != 0) {
            out.push_back(ComposeSyllable(c, v, j));
        } else if (c != 0) {
            out.push_back(c);
        } else if (v != 0) {
            out.push_back(v);
        }
        c = 0; v = 0; j = 0;
    };

    for (char ch : text) {
        wchar_t k = LookupKeyMap(ch);
        if (k == 0) {
            flush();
            out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(ch)));
            continue;
        }
        if (LookupCho(k) >= 0) {
            if (c != 0 && v != 0) {
                if (j == 0 && LookupJong(k) >= 0) {
                    j = k;
                } else if (j != 0) {
                    wchar_t combined = CombineJong(j, k);
                    if (combined != 0) {
                        j = combined;
                    } else {
                        flush();
                        c = k;
                    }
                } else {
                    flush();
                    c = k;
                }
            } else {
                flush();
                c = k;
            }
        } else {
            if (c != 0 && v == 0) {
                v = k;
            } else if (c != 0 && v != 0 && j == 0) {
                wchar_t combined = CombineVowel(v, k);
                if (combined != 0) {
                    v = combined;
                } else {
                    flush();
                    v = k;
                }
            } else if (c != 0 && v != 0 && j != 0) {
                JamoPair pair{};
                if (SplitJong(j, pair)) {
                    j = pair.first;
                    flush();
                    c = pair.second;
                    v = k;
                } else {
                    wchar_t nj = j;
                    j = 0;
                    flush();
                    c = nj;
                    v = k;
                }
            } else {
                flush();
                v = k;
            }
        }
    }
    flush();
    return out;
}

bool IsValidKoreanToken(const std::string& rawToken) {
    std::string_view token = rawToken;
    while (!token.empty() && IsEndPunct(token.back()))
        token.remove_suffix(1);

    if (token.empty() || !IsAllAlpha(token))
        return false;

    std::string lower = ToLowerString(token);
    if (ContainsString(kEnSkip, lower))
        return false;

    if (lower.size() >= 2 && IsChatJamoKey(lower[0]) && IsAllSameChar(lower))
        return true;

    std::wstring kor = EngToKor(std::string(token));
    if (kor.empty())
        return false;

    for (wchar_t ch : kor) {
        if (ch < 0xAC00 || ch > 0xD7A3)
            return false;
    }
    return true;
}

bool IsValidKoreanSequence(const std::string& buf) {
    std::string trimmed = TrimAscii(buf);
    if (trimmed.empty())
        return false;

    bool hasWord = false;
    for (std::string_view tok : SplitSpaces(trimmed)) {
        if (tok.empty()) continue;
        if (IsAllEndPunct(tok)) continue;
        hasWord = true;
        if (!IsValidKoreanToken(std::string(tok)))
            return false;
    }
    return hasWord;
}

bool ShouldConvertEngToKor(const std::string& rawBuf, std::wstring& converted) {
    converted.clear();
    std::string cleaned = LTrimAscii(rawBuf);
    if (!IsValidKoreanSequence(cleaned))
        return false;
    converted = EngToKor(cleaned);
    return !converted.empty() && !EqualsWideAscii(converted, cleaned);
}

// --- KorImeTracker ---

void KorImeTracker::Reset() {
    committedChunks_.clear();
    c_ = 0; cRaw_.clear();
    v_ = 0; vRaw_.clear();
    j_ = 0; jRaw_.clear();
}

std::string KorImeTracker::ActiveRaw() const {
    return cRaw_ + vRaw_ + jRaw_;
}

std::wstring KorImeTracker::ComposeActive() const {
    if (c_ != 0 && v_ != 0)
        return std::wstring(1, ComposeSyllable(c_, v_, j_));
    std::wstring out;
    if (c_ != 0) out.push_back(c_);
    if (v_ != 0) out.push_back(v_);
    return out;
}

void KorImeTracker::CommitActive() {
    std::string raw = ActiveRaw();
    if (!raw.empty()) {
        committedChunks_.push_back({std::move(raw), ComposeActive()});
        c_ = 0; cRaw_.clear();
        v_ = 0; vRaw_.clear();
        j_ = 0; jRaw_.clear();
    }
}

void KorImeTracker::FeedChar(char ch) {
    wchar_t k = LookupKeyMap(ch);
    if (k == 0) {
        CommitActive();
        committedChunks_.push_back({std::string(1, ch), std::wstring(1, static_cast<wchar_t>(static_cast<unsigned char>(ch)))});
        return;
    }

    if (LookupCho(k) >= 0) {
        if (c_ != 0 && v_ != 0) {
            if (j_ == 0 && LookupJong(k) >= 0) {
                j_ = k;
                jRaw_.assign(1, ch);
            } else if (j_ != 0) {
                wchar_t combined = CombineJong(j_, k);
                if (combined != 0) {
                    j_ = combined;
                    jRaw_.push_back(ch);
                } else {
                    CommitActive();
                    c_ = k;
                    cRaw_.assign(1, ch);
                }
            } else {
                CommitActive();
                c_ = k;
                cRaw_.assign(1, ch);
            }
        } else {
            CommitActive();
            c_ = k;
            cRaw_.assign(1, ch);
        }
    } else {
        if (c_ != 0 && v_ == 0) {
            v_ = k;
            vRaw_.assign(1, ch);
        } else if (c_ != 0 && v_ != 0 && j_ == 0) {
            wchar_t combined = CombineVowel(v_, k);
            if (combined != 0) {
                v_ = combined;
                vRaw_.push_back(ch);
            } else {
                CommitActive();
                v_ = k;
                vRaw_.assign(1, ch);
            }
        } else if (c_ != 0 && v_ != 0 && j_ != 0) {
            JamoPair pair{};
            if (SplitJong(j_, pair)) {
                wchar_t prevCode = ComposeSyllable(c_, v_, pair.first);
                std::string prevRaw = cRaw_ + vRaw_ + jRaw_.substr(0, 1);
                committedChunks_.push_back({std::move(prevRaw), std::wstring(1, prevCode)});
                c_ = pair.second;
                cRaw_ = jRaw_.substr(1, 1);
                v_ = k;
                vRaw_.assign(1, ch);
                j_ = 0; jRaw_.clear();
            } else {
                wchar_t prevCode = ComposeSyllable(c_, v_, 0);
                std::string prevRaw = cRaw_ + vRaw_;
                committedChunks_.push_back({std::move(prevRaw), std::wstring(1, prevCode)});
                c_ = j_;
                cRaw_ = jRaw_;
                v_ = k;
                vRaw_.assign(1, ch);
                j_ = 0; jRaw_.clear();
            }
        } else {
            CommitActive();
            v_ = k;
            vRaw_.assign(1, ch);
        }
    }
}

void KorImeTracker::Backspace() {
    if (j_ != 0) {
        JamoPair pair{};
        if (jRaw_.size() == 2 && SplitJong(j_, pair)) {
            j_ = pair.first;
            jRaw_.resize(1);
        } else {
            j_ = 0;
            jRaw_.clear();
        }
    } else if (v_ != 0) {
        if (vRaw_.size() == 2) {
            char firstChar = vRaw_[0];
            v_ = LookupKeyMap(firstChar);
            vRaw_.resize(1);
        } else {
            v_ = 0;
            vRaw_.clear();
        }
    } else if (c_ != 0) {
        c_ = 0;
        cRaw_.clear();
    } else if (!committedChunks_.empty()) {
        committedChunks_.pop_back();
    }
}

std::string KorImeTracker::GetRawText() const {
    std::string out;
    for (const auto& chunk : committedChunks_)
        out += chunk.raw;
    out += ActiveRaw();
    return out;
}

std::wstring KorImeTracker::GetScreenText() const {
    std::wstring out;
    for (const auto& chunk : committedChunks_)
        out += chunk.text;
    out += ComposeActive();
    return out;
}

std::size_t KorImeTracker::GetScreenLen() const {
    return GetScreenText().size();
}

void KorImeTracker::TrimLeadingSpaces() {
    std::size_t i = 0;
    while (i < committedChunks_.size() && committedChunks_[i].raw == " ")
        ++i;
    if (i > 0)
        committedChunks_.erase(committedChunks_.begin(), committedChunks_.begin() + static_cast<std::ptrdiff_t>(i));
}

void KorImeTracker::LimitLength(std::size_t maxChars) {
    while (!committedChunks_.empty() && GetRawText().size() > maxChars)
        committedChunks_.erase(committedChunks_.begin());
}

// --- Kor -> Eng validation ---

bool HasLoneJamo(const std::wstring& korText) {
    for (wchar_t ch : korText) {
        if (ch >= 0x3131 && ch <= 0x3163)
            return true;
    }
    return false;
}

bool IsAllSameChar(const std::string& str) {
    if (str.size() <= 1) return true;
    char first = ToLowerAscii(str[0]);
    for (char ch : str) {
        if (ToLowerAscii(ch) != first)
            return false;
    }
    return true;
}

bool IsMistypedEnglishToken(const std::string& rawToken) {
    std::string_view core = rawToken;
    while (!core.empty() && IsTokenEdgePunct(core.front()))
        core.remove_prefix(1);
    while (!core.empty() && IsTokenEdgePunct(core.back()))
        core.remove_suffix(1);
    if (core.empty()) return false;

    std::size_t alphaCount = 0;
    for (char ch : core) {
        if (IsAlphaAscii(ch)) ++alphaCount;
    }
    if (alphaCount < 2) return false;

    if (IsAllAlpha(core)) {
        std::string lower = ToLowerString(core);
        if (ContainsString(kKorSlangSkip, lower))
            return false;
        if (IsAllSameChar(lower))
            return false;
        if (ContainsString(kEnForceKor2Eng, lower))
            return true;
        return HasLoneJamo(EngToKor(std::string(core)));
    }

    // Mixed symbols/digits (URL, filename, snake_case, kebab-case, etc.)
    bool hasMistypedRun = false;
    std::size_t pos = 0;
    while (pos < core.size()) {
        while (pos < core.size() && !IsAlphaAscii(core[pos])) ++pos;
        std::size_t start = pos;
        while (pos < core.size() && IsAlphaAscii(core[pos])) ++pos;
        std::size_t len = pos - start;
        if (len >= 2) {
            std::string run(core.substr(start, len));
            std::string lowerRun = ToLowerString(run);
            if (!IsAllSameChar(lowerRun)) {
                if (ContainsString(kEnForceKor2Eng, lowerRun) || HasLoneJamo(EngToKor(run)))
                    hasMistypedRun = true;
            }
        }
    }
    return hasMistypedRun;
}

bool ShouldConvertKorToEng(KorImeTracker& tracker, std::string& rawOut, std::size_t& screenLenOut) {
    rawOut.clear();
    screenLenOut = 0;

    tracker.TrimLeadingSpaces();
    std::string raw = tracker.GetRawText();
    std::wstring screen = tracker.GetScreenText();
    std::string trimmed = TrimAscii(raw);
    if (trimmed.empty() || EqualsWideAscii(screen, raw))
        return false;

    bool hasMistypedWord = false;
    for (std::string_view tok : SplitSpaces(trimmed)) {
        if (tok.empty()) continue;
        if (IsAllNonWordSymbols(tok)) continue;
        if (!IsMistypedEnglishToken(std::string(tok)))
            return false;
        hasMistypedWord = true;
    }

    if (!hasMistypedWord)
        return false;

    rawOut = std::move(raw);
    screenLenOut = screen.size();
    return screenLenOut > 0;
}

int CompareSemVer(const std::string& v1, const std::string& v2) {
    auto parse = [](const std::string& v) {
        std::string s = TrimAscii(v);
        if (!s.empty() && (s[0] == 'v' || s[0] == 'V'))
            s.erase(s.begin());
        std::size_t dash = s.find('-');
        if (dash != std::string::npos)
            s.resize(dash);
        std::vector<int> parts;
        std::size_t pos = 0;
        while (pos <= s.size()) {
            std::size_t dot = s.find('.', pos);
            std::string_view seg = (dot == std::string::npos) ? std::string_view(s).substr(pos)
                                                              : std::string_view(s).substr(pos, dot - pos);
            int val = 0;
            bool ok = !seg.empty();
            for (char ch : seg) {
                if (!IsDigitAscii(ch)) { ok = false; break; }
                val = val * 10 + (ch - '0');
            }
            parts.push_back(ok ? val : 0);
            if (dot == std::string::npos) break;
            pos = dot + 1;
        }
        return parts;
    };

    auto p1 = parse(v1);
    auto p2 = parse(v2);
    std::size_t maxLen = std::max(p1.size(), p2.size());
    for (std::size_t i = 0; i < maxLen; ++i) {
        int n1 = (i < p1.size()) ? p1[i] : 0;
        int n2 = (i < p2.size()) ? p2[i] : 0;
        if (n1 > n2) return 1;
        if (n1 < n2) return -1;
    }
    return 0;
}

} // namespace haneng
