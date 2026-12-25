#include "backdrop.h"
#include "screen.h"
#include "zone_painter.h"
#include <algorithm>

static const wchar_t kBodyClass[] = L"DesktopOrgZone", kTitleClass[] = L"DesktopOrgTitle";
static const BYTE kBodyAlpha = 110, kTitleAlpha = 210;

struct ZonePart { COLORREF color; std::wstring title; int dpi; bool isTitle; };

struct DesktopHost {
    HWND parent = nullptr;    // window that hosts our zones, null = not found
    HWND iconView = nullptr;  // SHELLDLL_DefView
    HWND owner = nullptr;     // top-level window holding the icons
    HWND above = HWND_TOP;    // sibling the zones go directly below
};

static BOOL CALLBACK FindIconHost(HWND hwnd, LPARAM lp) {
    HWND view = FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr);
    if (!view) return TRUE;
    *reinterpret_cast<HWND*>(lp) = hwnd;
    return FALSE;
}

// The desktop window layout is undocumented and differs between Windows versions.
static DesktopHost LookForHost(HWND progman) {
    DesktopHost r;
    HWND host = nullptr;
    EnumWindows(FindIconHost, reinterpret_cast<LPARAM>(&host));
    if (!host) return r;
    r.iconView = FindWindowExW(host, nullptr, L"SHELLDLL_DefView", nullptr);
    r.owner = host;

    if (GetWindowLongPtrW(progman, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) {
        // Windows 11 24H2 and later: icons and wallpaper are layered siblings inside Progman.
        if (host == progman) { r.parent = progman; r.above = r.iconView; }
    } else if (host != progman) {
        // Windows 10 to 11 23H2: the WorkerW right behind the icon host.
        r.parent = FindWindowExW(nullptr, host, L"WorkerW", nullptr);
    }
    return r;
}

static DesktopHost FindHost() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return {};
    // Explorer separates the wallpaper from the icons when asked. It can take over 100 ms to answer, and
    // the separation lasts as long as that desktop window does, so ask once per desktop window.
    static HWND asked = nullptr;
    if (asked == progman) {
        DesktopHost r = LookForHost(progman);
        if (r.parent) return r;
    }
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_ABORTIFHUNG, 1000, &ignored);
    DesktopHost r = LookForHost(progman);
    asked = r.parent ? progman : nullptr;
    return r;
}

static LRESULT CALLBACK ZoneProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* part = reinterpret_cast<ZonePart*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r;
        GetClientRect(hwnd, &r);
        if (part && part->isTitle) PaintZoneTitle(dc, r, part->color, part->title, part->dpi);
        else if (part) PaintZoneBody(dc, r, part->color);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCDESTROY:  // also reached when Explorer takes our windows down with it
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        delete part;
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool RegisterZoneClasses() {
    static const bool ok = [] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = ZoneProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kBodyClass;
        bool body = RegisterClassW(&wc) != 0;
        wc.lpszClassName = kTitleClass;
        return body && RegisterClassW(&wc) != 0;
    }();
    return ok;
}

// Uses a constant alpha per window: the 24H2 desktop silently ignores UpdateLayeredWindow content.
static HWND CreatePart(const Box& r, const ZonePart& part, const DesktopHost& host) {
    POINT pos{r.left, r.top};
    DWORD style = WS_POPUP, ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    if (host.parent) {
        style = WS_CHILD;
        ex |= WS_EX_NOPARENTNOTIFY;  // creating and destroying must not wait for Explorer
        MapWindowPoints(nullptr, host.parent, &pos, 1);
    }
    HWND hwnd = CreateWindowExW(ex, part.isTitle ? kTitleClass : kBodyClass, L"", style, pos.x, pos.y, r.Width(), r.Height(),
                                host.parent ? host.parent : host.owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) return nullptr;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(new ZonePart(part)));
    if (!SetLayeredWindowAttributes(hwnd, 0, part.isTitle ? kTitleAlpha : kBodyAlpha, LWA_ALPHA)) {
        DestroyWindow(hwnd);
        return nullptr;
    }
    // Fallback: owned by the desktop, so it stays above the icons and below every application window.
    HWND after = host.parent ? host.above : host.owner ? GetWindow(host.owner, GW_HWNDPREV) : HWND_BOTTOM;
    SetWindowPos(hwnd, after ? after : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return hwnd;
}

bool Backdrop::Show(const std::vector<Zone>& zones, bool behindIcons) {
    Clear();
    if (!RegisterZoneClasses()) return false;
    DesktopHost host = FindHost();
    if (!host.iconView) return false;  // no desktop right now (Explorer is restarting): nothing to attach to
    if (!behindIcons) host.parent = nullptr;
    for (int pass = 0; pass < 2; ++pass) {
        m_fallback = !host.parent;
        m_parent = host.parent;
        m_iconView = host.iconView;
        bool ok = true;
        // Placed below the previous one each time, so go from the topmost zone down.
        for (size_t i = zones.size(); ok && i-- > 0;) {
            const Box& r = zones[i].rect;
            const int dpi = DpiAt(r), split = std::min(r.top + TitleHeight(dpi), r.bottom);
            for (bool title : {true, false}) {
                Box part = title ? Box{r.left, r.top, r.right, split} : Box{r.left, split, r.right, r.bottom};
                if (part.Height() <= 0) continue;
                HWND w = CreatePart(part, {zones[i].color, zones[i].name, dpi, title}, host);
                if (!w) { ok = false; break; }
                m_windows.push_back(w);
                if (host.parent) host.above = w;
            }
        }
        if (ok) return true;
        Clear();
        if (!host.parent) return false;
        host.parent = nullptr;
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

bool Backdrop::CanLeaveFallback() const { return m_fallback && FindHost().parent != nullptr; }
