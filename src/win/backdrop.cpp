#include "backdrop.h"
#include "screen.h"
#include "zone_painter.h"

static const wchar_t kClass[] = L"DesktopOrgZone";

struct DesktopHost {
    HWND parent = nullptr;    // window that hosts our zones, null = not found
    HWND iconView = nullptr;  // SHELLDLL_DefView
    HWND above = HWND_TOP;    // sibling the zones go directly below
};

static BOOL CALLBACK FindIconHost(HWND hwnd, LPARAM lp) {
    HWND view = FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr);
    if (!view) return TRUE;
    *reinterpret_cast<HWND*>(lp) = hwnd;
    return FALSE;
}

// The desktop window layout is undocumented and differs between Windows versions.
static DesktopHost FindHost() {
    DesktopHost r;
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return r;
    // Asks Explorer to separate the wallpaper from the icons.
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &ignored);

    HWND host = nullptr;
    EnumWindows(FindIconHost, reinterpret_cast<LPARAM>(&host));
    if (!host) return r;
    r.iconView = FindWindowExW(host, nullptr, L"SHELLDLL_DefView", nullptr);

    if (GetWindowLongPtrW(progman, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) {
        // Windows 11 24H2 and later: icons and wallpaper are layered siblings inside Progman.
        if (host == progman) { r.parent = progman; r.above = r.iconView; }
    } else if (host != progman) {
        // Windows 10 to 11 23H2: the WorkerW right behind the icon host.
        r.parent = FindWindowExW(nullptr, host, L"WorkerW", nullptr);
    }
    return r;
}

static LRESULT CALLBACK ZoneProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool RegisterZoneClass() {
    static ATOM atom = [] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = ZoneProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        return RegisterClassW(&wc);
    }();
    return atom != 0;
}

static HWND CreateZoneWindow(const Zone& z, const DesktopHost& host) {
    const Box& r = z.rect;
    POINT pos{r.left, r.top};
    DWORD style = WS_POPUP, ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    if (host.parent) {
        style = WS_CHILD;
        MapWindowPoints(nullptr, host.parent, &pos, 1);
    }
    HWND hwnd = CreateWindowExW(ex, kClass, L"", style, pos.x, pos.y, r.Width(), r.Height(),
                                host.parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) return nullptr;

    bool ok = false;
    if (HBITMAP bmp = RenderZone(z, DpiAt(r))) {
        HDC dc = CreateCompatibleDC(nullptr);
        HGDIOBJ old = SelectObject(dc, bmp);
        POINT src{0, 0};
        SIZE size{r.Width(), r.Height()};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ok = UpdateLayeredWindow(hwnd, nullptr, nullptr, &size, dc, &src, 0, &blend, ULW_ALPHA) != FALSE;
        SelectObject(dc, old);
        DeleteDC(dc);
        DeleteObject(bmp);
    }
    if (!ok) { DestroyWindow(hwnd); return nullptr; }
    SetWindowPos(hwnd, host.parent ? host.above : HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return hwnd;
}

bool Backdrop::Show(const std::vector<Zone>& zones) {
    Clear();
    if (!RegisterZoneClass()) return false;
    DesktopHost host = FindHost();
    for (int pass = 0; pass < 2; ++pass) {
        m_fallback = !host.parent;
        m_parent = host.parent;
        m_iconView = host.iconView;
        bool ok = true;
        // Placed below the previous one each time, so go from the topmost zone down.
        for (size_t i = zones.size(); ok && i-- > 0;) {
            HWND w = CreateZoneWindow(zones[i], host);
            if (!w) { ok = false; break; }
            m_windows.push_back(w);
            if (host.parent) host.above = w;
        }
        if (ok) return true;
        Clear();
        if (!host.parent) return false;
        host = DesktopHost{nullptr, host.iconView, HWND_TOP};
    }
    return false;
}

void Backdrop::Clear() {
    for (HWND w : m_windows) if (IsWindow(w)) DestroyWindow(w);
    m_windows.clear();
    m_parent = m_iconView = nullptr;
}

bool Backdrop::IsAlive() const {
    if (!m_iconView || !IsWindow(m_iconView)) return false;
    if (!m_fallback && !IsWindow(m_parent)) return false;
    for (HWND w : m_windows) if (!IsWindow(w)) return false;
    return true;
}
