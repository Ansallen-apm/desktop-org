#include "rules.h"
#include <set>
#include <algorithm>
#include <cwctype>

const wchar_t* const kFolderRule   = L"<folder>";
const wchar_t* const kShortcutRule = L"<shortcut>";

// The C library only folds ASCII without a locale; file names also use accented Latin, Greek and Cyrillic.
static wchar_t LowerChar(wchar_t c) {
    if (c < 0x80) return (c >= L'A' && c <= L'Z') ? wchar_t(c + 32) : c;
    if ((c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3A9 && c != 0x3A2) || (c >= 0x410 && c <= 0x42F)) return wchar_t(c + 32);
    if (c >= 0x400 && c <= 0x40F) return wchar_t(c + 80);
    if (c == 0x130 || c == 0x131) return c;  // dotted capital I and dotless small i are not a pair
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return (c & 1) ? c : wchar_t(c + 1);  // pairs: even is upper
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? wchar_t(c + 1) : c;  // pairs: odd is upper
    if (c == 0x178) return 0xFF;
    return c;
}

std::wstring ToLower(std::wstring s) {
    for (wchar_t& c : s) c = LowerChar(c);
    return s;
}

std::wstring Trim(const std::wstring& s) {
    const wchar_t* ws = L" \t\r\n\x3000";
    size_t b = s.find_first_not_of(ws);
    if (b == std::wstring::npos) return L"";
    return s.substr(b, s.find_last_not_of(ws) - b + 1);
}

std::wstring GetExtension(const std::wstring& fileName) {
    size_t dot = fileName.find_last_of(L'.');
    if (dot == std::wstring::npos || dot + 1 == fileName.size()) return L"";
    return ToLower(fileName.substr(dot));
}

bool IsShortcutExtension(const std::wstring& ext) { return ext == L".lnk" || ext == L".url"; }

static std::wstring NormalizeRule(const std::wstring& raw) {
    std::wstring t = ToLower(raw);
    if (t == kFolderRule || t == kShortcutRule) return t;
    if (!t.empty() && t[0] == L'*') t.erase(0, 1);  // accept "*.pdf"
    if (t.find(L'.') == std::wstring::npos) t = L"." + t;
    if (t.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) return L"";
    return GetExtension(t);  // only the last extension of a file name is ever matched
}

std::vector<std::wstring> ParseRules(const std::wstring& text, std::vector<std::wstring>* invalid) {
    const wchar_t* sep = L",; \t\r\n\x3000\xFF0C\xFF1B\x3001";
    std::vector<std::wstring> out;
    std::set<std::wstring> seen;
    size_t pos = 0;
    while ((pos = text.find_first_not_of(sep, pos)) != std::wstring::npos) {
        size_t end = text.find_first_of(sep, pos);
        if (end == std::wstring::npos) end = text.size();
        std::wstring raw = text.substr(pos, end - pos), rule = NormalizeRule(raw);
        if (rule.empty()) {
            if (invalid) invalid->push_back(raw);
        } else if (seen.insert(rule).second) {
            out.push_back(rule);
        }
        pos = end;
    }
    return out;
}

std::wstring JoinRules(const std::vector<std::wstring>& rules) {
    std::wstring s;
    for (const auto& r : rules) s += (s.empty() ? L"" : L", ") + r;
    return s;
}

int FindRuleOwner(const std::vector<Zone>& zones, const std::wstring& rule) {
    for (size_t i = 0; i < zones.size(); ++i)
        for (const auto& r : zones[i].rules)
            if (r == rule) return static_cast<int>(i);
    return -1;
}

int FindTargetZone(const std::vector<Zone>& zones, ItemKind kind, const std::wstring& fileName) {
    if (kind == ItemKind::System) return -1;
    if (kind == ItemKind::Folder) return FindRuleOwner(zones, kFolderRule);
    std::wstring ext = GetExtension(fileName);
    if (ext.empty()) return -1;
    int owner = FindRuleOwner(zones, ext);  // an explicit ".lnk" beats the generic shortcut rule
    if (owner < 0 && IsShortcutExtension(ext)) owner = FindRuleOwner(zones, kShortcutRule);
    return owner;
}
