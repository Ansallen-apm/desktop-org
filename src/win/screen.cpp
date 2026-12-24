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
