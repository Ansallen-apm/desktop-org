#include "screen.h"
#include <shellscalingapi.h>
#include <algorithm>

Box VirtualScreen() {
    int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}

Box PrimaryWorkArea() {
    RECT r{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    return ToBox(r);
}

int DpiAt(const Box& b) {
    RECT r = ToRect(b);
    UINT x = 96, y = 96;
    if (FAILED(GetDpiForMonitor(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &x, &y))) return 96;
    return static_cast<int>(x);
}

Box WorkAreaOf(const Box& b) {
    RECT r = ToRect(b);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi)) return PrimaryWorkArea();
    return ToBox(mi.rcWork);
}

int Scale(int v, int dpi) { return MulDiv(v, dpi, 96); }

Box BringOnScreen(const Box& b) {
    RECT r = ToRect(b);
    if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) return b;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi)) return b;
    Box w = ToBox(mi.rcWork);
    int x = std::max(w.left, std::min(b.left, w.right - b.Width()));
    int y = std::max(w.top, std::min(b.top, w.bottom - b.Height()));
    return b.Offset(x - b.left, y - b.top);
}

std::vector<Zone> BringOnScreen(std::vector<Zone> zones) {
    for (Zone& z : zones) z.rect = BringOnScreen(z.rect);
    return zones;
}

int TitleHeight(int dpi) { return Scale(32, dpi); }

Box ContentRect(const Box& z) {
    int dpi = DpiAt(z), pad = Scale(4, dpi);
    return {z.left + pad, z.top + TitleHeight(dpi), z.right - pad, z.bottom - pad};
}

static bool NameLessWindows(const std::wstring& a, const std::wstring& b) {
    return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS,
                           a.c_str(), -1, b.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
}

ScreenInfo MakeScreenInfo() {
    ScreenInfo s;
    s.contentRect = [](const Box& z) { return ContentRect(z); };
    s.workArea = [](const Box& z) { return WorkAreaOf(z); };
    s.nameLess = NameLessWindows;
    return s;
}

bool SystemUsesTraditionalChinese() {
    LANGID id = GetUserDefaultUILanguage();
    if (PRIMARYLANGID(id) != LANG_CHINESE) return false;
    WORD sub = SUBLANGID(id);
    return sub == SUBLANG_CHINESE_TRADITIONAL || sub == SUBLANG_CHINESE_HONGKONG || sub == SUBLANG_CHINESE_MACAU;
}
