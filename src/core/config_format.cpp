#include "config_format.h"
#include <set>
#include "rules.h"
#include <algorithm>
#include <cwchar>
#include <map>
#include <sstream>

using Section = std::map<std::wstring, std::wstring>;

static std::wstring OneLine(std::wstring s) {
    for (wchar_t& c : s) if (c < 0x20) c = L' ';
    return Trim(s);
}

std::wstring SerializeConfig(const std::vector<Zone>& zones) {
    std::wostringstream o;
    o << L"[Zones]\r\nVersion=2\r\nCount=" << std::to_wstring(zones.size()) << L"\r\n";
    for (size_t i = 0; i < zones.size(); ++i) {
        const Zone& z = zones[i];
        o << L"\r\n[Zone" << std::to_wstring(i) << L"]\r\nName=" << OneLine(z.name)
          << L"\r\nLeft="   << std::to_wstring(z.rect.left)  << L"\r\nTop="    << std::to_wstring(z.rect.top)
          << L"\r\nRight="  << std::to_wstring(z.rect.right) << L"\r\nBottom=" << std::to_wstring(z.rect.bottom)
          << L"\r\nColor="  << std::to_wstring(z.color)      << L"\r\nExtensions=" << JoinRules(z.rules) << L"\r\n";
    }
    return o.str();
}

static bool GetInt(const Section& s, const wchar_t* key, long long& out) {
    auto it = s.find(key);
    if (it == s.end() || it->second.empty()) return false;
    wchar_t* end = nullptr;
    const long long v = std::wcstoll(it->second.c_str(), &end, 10);
    if (*end != L'\0') return false;
    out = v;
    return true;
}

ConfigStatus ParseConfig(const std::wstring& text, std::vector<Zone>& zones, int* skipped) {
    zones.clear();
    if (skipped) *skipped = 0;
    std::map<std::wstring, Section> sections;
    std::wistringstream in(text);
    std::wstring line, cur;
    while (std::getline(in, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == L';') continue;
        if (line.front() == L'[' && line.back() == L']') {
            cur = ToLower(line.substr(1, line.size() - 2));
            sections[cur];
            continue;
        }
        size_t eq = line.find(L'=');
        if (eq != std::wstring::npos)
            sections[cur][ToLower(Trim(line.substr(0, eq)))] = Trim(line.substr(eq + 1));
    }

    std::set<std::wstring> owned;
    long long count = 0, version = 1;
    if (!GetInt(sections[L"zones"], L"count", count) || count < 0 || count > 1000) return ConfigStatus::Invalid;
    // A version line that is there but unreadable is damage, not a file from version 1 (which had none).
    if (!GetInt(sections[L"zones"], L"version", version) && sections[L"zones"].count(L"version")) return ConfigStatus::Invalid;

    for (long long i = 0; i < count; ++i) {
        auto it = sections.find(L"zone" + std::to_wstring(i));
        if (skipped) ++*skipped;  // until it turns out to be usable
        if (it == sections.end()) continue;
        const Section& s = it->second;
        long long l, t, r, b, color = 0;
        if (!GetInt(s, L"left", l) || !GetInt(s, L"top", t) || !GetInt(s, L"right", r) || !GetInt(s, L"bottom", b))
            continue;
        const long long lim = 1000000;
        if (l < -lim || t < -lim || r > lim || b > lim || r <= l || b <= t) continue;
        if (skipped) --*skipped;
        GetInt(s, L"color", color);
        Zone z;
        z.rect  = {int(l), int(t), int(r), int(b)};
        z.color = static_cast<std::uint32_t>(color) & 0xFFFFFF;
        auto name = s.find(L"name");
        if (name != s.end()) z.name = name->second;
        auto ext = s.find(L"extensions");
        if (ext != s.end())
            for (const auto& rule : ParseRules(ext->second))
                if (owned.insert(rule).second) z.rules.push_back(rule);  // first zone wins
        zones.push_back(z);
    }
    if (count > 0 && zones.empty()) return ConfigStatus::Invalid;
    return version >= 2 ? ConfigStatus::Ok : ConfigStatus::Legacy;
}

void ConvertLegacyCoordinates(std::vector<Zone>& zones, Pt o, int dpi) {
    auto f = [dpi](int v) { return static_cast<int>(static_cast<long long>(v) * dpi / 96); };
    for (Zone& z : zones)
        z.rect = Box{f(z.rect.left), f(z.rect.top), f(z.rect.right), f(z.rect.bottom)}.Offset(o.x, o.y);
}

bool LostAllRules(const std::vector<Zone>& zones) {
    return !zones.empty() && std::all_of(zones.begin(), zones.end(), [](const Zone& z) { return z.rules.empty(); });
}
